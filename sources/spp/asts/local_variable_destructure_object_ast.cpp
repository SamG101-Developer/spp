module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.local_variable_destructure_object_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.destructure_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_member_ast;
import spp.asts.class_prototype_ast;
import spp.asts.class_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_destructure_attribute_binding_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.local_variable_destructure_skip_single_argument_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.lex.tokens;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LocalVariableDestructureObjectAst::LocalVariableDestructureObjectAst(
  decltype(Type) &&type,
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  LocalVariableDestructureAst(std::move(tok_l), std::move(elems), std::move(tok_r)),
  Type(std::move(type)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_PARENTHESIS, "(");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_PARENTHESIS, ")");
}

spp::asts::LocalVariableDestructureObjectAst::~LocalVariableDestructureObjectAst() = default;

auto spp::asts::LocalVariableDestructureObjectAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL->PosStart();
}

auto spp::asts::LocalVariableDestructureObjectAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR->PosEnd();
}

auto spp::asts::LocalVariableDestructureObjectAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<LocalVariableDestructureObjectAst>(
    AstCloneShared(Type),
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  _CloneInto(*c);
  return c;
}

auto spp::asts::LocalVariableDestructureObjectAst::ToString() const -> Str {
  return (Type != nullptr ? Type->ToString() : Str()) + _PatternString();
}

auto spp::asts::LocalVariableDestructureObjectAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS_AND_UID;

  // Get the value and analyse it and the type.
  const auto val = meta->LetStatementValue;
  const auto val_type = val->InferType(sm, meta);
  // The arguments not written are the value's ("let Box(v) = b").
  Type = type_resolution::AnalyseInferredType(*Type, {.Subject = val_type}, *sm, *meta);

  auto const *const cls_sym = sm->CurrentScope->FindTypeSymbol(Type.get());
  const auto cls_proto = cls_sym->Type;
  using Members = decltype(cls_proto->Impl->Members);
  const auto cls_attrs = cls_proto != nullptr
    ? Span<typename Members::value_type const>(cls_proto->Impl->Members)
    : Span<typename Members::value_type const>();

  const auto attributes = cls_attrs
    | genex::views::ptr
    | genex::views::cast_dynamic<ClassAttributeAst*>
    | genex::to<Vec>();

  const auto assigned_attributes = Elems
    | genex::views::ptr
    | genex::views::filter([](auto const &x) {
      return x->template To<LocalVariableDestructureSkipMultipleArgumentsAst>() == nullptr;
    })
    | genex::views::transform([](auto const &x) { return x->ExtractName(); })
    | genex::to<Vec>();

  const auto missing_attributes = attributes
    | genex::views::transform([](auto const &x) { return x->Name; })
    | genex::to<Vec>()
    | genex::views::not_in(assigned_attributes, genex::meta::deref, genex::meta::deref)
    | genex::to<Vec>();

  // A case pattern tests its subject rather than taking
  // it apart, so a borrowed subject is matched by a pattern
  // naming the bare type: "case p is Point(&x, ..)" where
  // "p" is a "&Point". The tuple and array destructures
  // already read past the convention here, because they
  // check the shape ("IsTypeTuple" / "IsTypeArray"). Manually
  // apply the same semantics here.
  const auto val_ref = TypeRef::Of(*val_type, *sm->CurrentScope);
  const auto type_ref = TypeRef::Of(*Type, *sm->CurrentScope);
  const auto same_type = type_compare::TypeEq(val_ref, type_ref, *sm->CurrentScope, *sm->CurrentScope);
  const auto conv_only_mismatch = _FromCasePattern
    and type_compare::TypeEq(val_ref.WithoutConvention(), type_ref, *sm->CurrentScope, *sm->CurrentScope);

  // A "dyn" value is not taken apart: where its fields are depends on its real type, which it does not know (as a
  // field read through it, E134), and a pattern naming another type ("is &C(..)" on a "&dyn A") is a downcast the
  // pattern does not make ("std::dynamic::downcast_ref" does). "Assignable" alone lets "&C" in, as an upcast. The
  // "dyn" type itself binding nothing tests a variant's member ("loop x in" a generator yielding "&dyn A").
  const auto names_dyn_whole = type_compare::TypeEq(
    val_ref.WithoutConvention(), type_ref.WithoutConvention(), *sm->CurrentScope, *sm->CurrentScope);
  if (type_predicates::IsTypeDyn(val_ref.WithoutConvention(), *sm->CurrentScope)
    and (not names_dyn_whole or not assigned_attributes.empty())) {
    Raise<SppDynFieldAccessError>(
      ERR_ARGS(*Type, val_ref.WithoutConvention().AstIn(*sm->CurrentScope)->ToString()));
  }

  // Check the type matches.
  RaiseIf<SppTypeMismatchError>(
    not (_FromCasePattern
      ? type_compare::Assignable(val_ref, type_ref, *sm->CurrentScope, *sm->CurrentScope)
      : same_type) and not conv_only_mismatch,
    ERR_ARGS(*val, *val_type, *Type, *Type));

  // Only 1 "multi-skip" allowed in a destructure, and it cannot be bound. A clone being analysed again starts its
  // "let"s afresh.
  const auto rest = destructure_utils::SingleRest(*this, Elems);
  _NewAsts.clear();
  RaiseIf<SppVariableObjectDestructureWithBoundRestPatternError>(
    rest != nullptr and rest->Binding != nullptr,
    ERR_ARGS(*this, *rest));

  // Check all attributes are provided unless there is a multi-skip. The attribute is shown from its class, which can be
  // in another file than the destructure.
  RaiseIf<SppArgumentMissingError>(
    not missing_attributes.empty() and rest == nullptr,
    ERR_ARGS(*missing_attributes[0], "attribute", *this, "destructure argument"));

  // Bind the value to a hidden temporary, and index that from every element, so the value is analysed and evaluated
  // once for the whole pattern.
  auto effective_val = destructure_utils::MaterializeDestructureValue(val, val_type, _TmpName, *sm, *meta);

  // Handle nested flow typing, like seen in the case pattern handler for object destructure. This narrows whatever the
  // elements index, so it is layered on top of the temporary rather than on the value.
  if (_FromCasePattern and not conv_only_mismatch and not same_type) {
    const auto uid_name = MakeShared<IdentifierAst>(PosStart(), Uid());
    auto uid_var = MakeUnique<LocalVariableSingleIdentifierAst>(nullptr, uid_name, nullptr);
    _CondLet = MakeUnique<LetStatementInitializedAst>(
      nullptr, std::move(uid_var), nullptr, nullptr, AstClone(effective_val));
    _CondLet->Stage7_AnalyseSemantics(sm, meta);
    _CondSymbol = sm->CurrentScope->FindVarSymbol(uid_name.get())->SharedFromThis<VariableSymbol>();

    // The copy names the value it narrows, which keeps owning it: a view of that value ("regions::IsView"), and the
    // narrowed symbol is it held as the member it narrows to ("o.<Some[T]>"). Binding it takes nothing, and nothing
    // drops it (the value's owner does).
    const auto viewed = regions::PlaceOf(*effective_val, *sm->CurrentScope);
    const auto addressable = viewed.has_value()
      and genex::none_of(viewed->Steps, [](auto const &step) { return step.Opaque; });
    if (addressable) {
      _CondSymbol->Kind = analyse::scopes::VariableKind::FlowNarrowing;
      _CondSymbol->ViewRoot = viewed->Root;
      _CondSymbol->ViewSteps = viewed->Steps | genex::views::transform(&regions::PlaceStep::Name) | genex::to<Vec>();
    }
    _FlowSymbol = MakeShared<VariableSymbol>(*_CondSymbol);
    _FlowSymbol->LlvmInfo = _CondSymbol->LlvmInfo;
    _FlowSymbol->Type = Type;
    if (addressable and type_predicates::IsTypeVariant(val_ref, *sm->CurrentScope)) {
      _FlowSymbol->ViewSteps.emplace_back(type_members::VariantMemberStep(type_ref));
    }

    if (Type->GetConvention() != nullptr) { _FlowSymbol->MemInfo->AstBorrowed = Type.get(); }
    _CondLet->Var->As<LocalVariableSingleIdentifierAst>()->Narrow(_FlowSymbol, *sm->CurrentScope);
    effective_val = uid_name.get();
  }

  // One "let" per attribute named, over that field of the value; a ".." converts to nothing.
  for (const auto elem : Elems | genex::views::ptr) {
    auto [name, var] = [&]() -> Pair<Shared<IdentifierAst>, Unique<LocalVariableAst>> {
      if (const auto single = elem->To<LocalVariableSingleIdentifierAst>()) {
        return {single->Name, AstClone(elem)};
      }
      if (const auto attr = elem->To<LocalVariableDestructureAttributeBindingAst>()) {
        return {attr->Name, AstClone(attr->Val)};
      }
      return {nullptr, nullptr};
    }();
    if (var == nullptr) { continue; }
    auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(nullptr, AstClone(name));
    destructure_utils::AddElementLet(
      std::move(var), MakeUnique<PostfixExpressionAst>(AstClone(effective_val), std::move(field)), _FromCasePattern,
      _NewAsts, sm, meta);
  }
}

SPP_MOD_END
