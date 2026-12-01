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
  Type(std::move(type)),
  TokL(std::move(tok_l)),
  Elems(std::move(elems)),
  TokR(std::move(tok_r)),
  _CondSymbol(nullptr),
  _FlowSymbol(nullptr),
  _CondLet(nullptr),
  _TmpName(nullptr) {
  //
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_PARENTHESIS, "(");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_PARENTHESIS, ")");
}

spp::asts::LocalVariableDestructureObjectAst::~LocalVariableDestructureObjectAst() = default;

auto spp::asts::LocalVariableDestructureObjectAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL->PosStart();
}

auto spp::asts::LocalVariableDestructureObjectAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR->PosEnd();
}

auto spp::asts::LocalVariableDestructureObjectAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<LocalVariableDestructureObjectAst>(
    AstCloneShared(Type),
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  c->_NewAsts = AstCloneVec(_NewAsts);
  c->_TmpName = AstCloneShared(_TmpName);
  return c;
}

auto spp::asts::LocalVariableDestructureObjectAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Type);
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Elems, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::LocalVariableDestructureObjectAst::BindsByMove() const -> bool {
  // A destructure binds if any of its elements does. An empty one, or one made only of skips, is a shape test and
  // takes nothing.
  return genex::any_of(Elems, [](auto const &elem) { return elem->BindsByMove(); });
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

  const auto multi_arg_skips = Elems
    | genex::views::ptr
    | genex::views::cast_dynamic<LocalVariableDestructureSkipMultipleArgumentsAst*>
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
      : type_compare::TypeEq(val_ref, type_ref, *sm->CurrentScope, *sm->CurrentScope)) and not conv_only_mismatch,
    ERR_ARGS(*val, *val_type, *Type, *Type));

  // Only 1 "multi-skip" allowed in a destructure.
  RaiseIf<SppMultipleRestPatternsError>(
    multi_arg_skips.size() > 1,
    ERR_ARGS(*this, *multi_arg_skips[0], *multi_arg_skips[1]));

  // Multi skips cannot be bound.
  RaiseIf<SppVariableObjectDestructureWithBoundRestPatternError>(
    not multi_arg_skips.empty() and multi_arg_skips[0]->Binding != nullptr,
    ERR_ARGS(*this, *multi_arg_skips[0]));

  // Check all attributes are provided unless there is a multi-skip. The attribute is shown from its class, which can be
  // in another file than the destructure.
  RaiseIf<SppArgumentMissingError>(
    not missing_attributes.empty() and multi_arg_skips.empty(),
    ERR_ARGS(*missing_attributes[0], "attribute", *this, "destructure argument"));

  // Bind the value to a hidden temporary, and index that from
  // every element, so the value is analysed and evaluated once
  // for the whole pattern. Effectively, materialize the rhs
  // and index on it.
  Shared<IdentifierAst> uid_name = nullptr;
  const ExpressionAst *effective_val = val;
  if (not expr_utils::IsPlace(*val, *sm->CurrentScope)
    and not meta->LetStatementFromUninitialized) {
    _TmpName = destructure_utils::BindDestructureTemporary(val, val_type, *sm);
    effective_val = _TmpName.get();
  }
  else {
    _TmpName = nullptr; // Clear from clone.
  }

  // Handle nested flow typing, like seen in the case pattern handler for object destructure. This narrows whatever the
  // elements index, so it is layered on top of the temporary rather than on the value.
  if (_FromCasePattern
    and not conv_only_mismatch
    and not type_compare::TypeEq(val_ref, type_ref, *sm->CurrentScope, *sm->CurrentScope)) {
    const auto uid = Uid();
    uid_name = MakeShared<IdentifierAst>(PosStart(), uid);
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

  // Create expanded "let" statements for each part of the
  // destructure.
  for (const auto elem : Elems | genex::views::ptr) {
    // Skip any conversion for unbound multi argument skipping.
    if (elem->To<LocalVariableDestructureSkipMultipleArgumentsAst>() != nullptr) {
    }

    // Skip any conversion for single argument skipping.
    else if (const auto cast_elem_1 = elem->To<LocalVariableSingleIdentifierAst>(); cast_elem_1 != nullptr) {
      auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(nullptr, AstClone(cast_elem_1->Name));
      auto pstfx = MakeUnique<PostfixExpressionAst>(AstClone(effective_val), std::move(field));
      auto new_ast = MakeUnique<
        LetStatementInitializedAst>(nullptr, AstClone(elem), nullptr, nullptr, std::move(pstfx));
      if (_FromCasePattern) { new_ast->Var->MarkFromCasePattern(); }
      new_ast->Stage7_AnalyseSemantics(sm, meta);
      _NewAsts.emplace_back(std::move(new_ast));
    }

    // Handle and other nested destructure or single identifier.
    else if (const auto cast_elem_2 = elem->To<LocalVariableDestructureAttributeBindingAst>(); cast_elem_2 != nullptr) {
      auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(nullptr, AstClone(cast_elem_2->Name));
      auto pstfx = MakeUnique<PostfixExpressionAst>(AstClone(effective_val), std::move(field));
      auto new_ast = MakeUnique<LetStatementInitializedAst>(
        nullptr, AstClone(cast_elem_2->Val), nullptr, nullptr, std::move(pstfx));
      if (_FromCasePattern) { new_ast->Var->MarkFromCasePattern(); }
      new_ast->Stage7_AnalyseSemantics(sm, meta);
      _NewAsts.emplace_back(std::move(new_ast));
    }
  }
}

auto spp::asts::LocalVariableDestructureObjectAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  destructure_utils::DestructureStage8(
    *this, _NewAsts, _TmpName, _CondLet.get(), _FromCasePattern, *sm, meta);
}

auto spp::asts::LocalVariableDestructureObjectAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Generate the value into the hidden temporary once, before
  // anything indexes it.
  IMPORT_UTILS_AND_UID;

  const auto _meta_guard = MetaGuard(meta);
  const auto llvm_subject = meta->LetStatementPrecomputedValue;
  meta->LetStatementPrecomputedValue = nullptr;

  if (_TmpName != nullptr) {
    destructure_utils::DestructureTempStage11(_TmpName, llvm_subject, *sm, meta, ctx);
  }

  // If flow typing introduced a temp variable, generate it. _FlowSymbol
  // replaced _CondSymbol in the symbol table (same scope, same string
  // key), so LocalVariableSingleIdentifierAst::Stage11 inside _CondLet
  // already sets _FlowSymbol->LlvmInfo->Alloca, so no copy needed.
  if (_CondLet) {
    _CondLet->Stage11_CodeGen(sm, meta, ctx);

    // Narrowing the type is not enough on its own when the value is a variant: its members live behind the
    // discriminant, so a member read against the variant's own address lands on the discriminant rather than on the
    // field. The case-pattern handler does this for a condition that is a plain name; a destructure reached any other
    // way - an element of a tuple pattern, most of all - arrives here instead, and was binding the tag as its first
    // field. The flow symbol is given its own llvm info to write into, because it shares the condition's up to here
    // and narrowing through that would move the condition itself onto the payload.
    if (_FlowSymbol != nullptr and _CondSymbol != nullptr and _CondSymbol->LlvmInfo->Alloca != nullptr) {
      const auto bare_cond_type = _CondSymbol->Type->WithoutConvention();
      if (type_predicates::IsTypeVariant(TypeRef::ForKindCheck(*bare_cond_type, *sm->CurrentScope), *sm->CurrentScope)) {
        const auto uid = "." + Uid();
        const auto variant_ty = sm->CurrentScope->FindTypeSymbol(
          bare_cond_type.get())->LlvmInfo->LlvmType;

        // A borrowed condition holds the address of the variant rather than the variant, so it is stepped through
        // first - the payload of the pointer itself is not a thing.
        auto variant_ptr = _CondSymbol->LlvmInfo->Alloca;
        if (_CondSymbol->Type->GetConvention() != nullptr) {
          variant_ptr = ctx->Builder.CreateLoad(
            llvm::PointerType::get(*ctx->Context, 0), variant_ptr, "destructure.subject" + uid);
        }

        _FlowSymbol->LlvmInfo = MakeShared<codegen::LlvmVarSymbolInfo>();
        _FlowSymbol->LlvmInfo->Alloca = codegen::GetVariantPayloadPtr(
          variant_ptr, variant_ty, "destructure.payload" + uid, ctx);
      }
    }
  }

  // Generate the "let" statements for each element.
  for (auto const &ast : _NewAsts) { ast->Stage11_CodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::LocalVariableDestructureObjectAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  destructure_utils::DestructureEvaluateCompTime(
    _NewAsts, _TmpName, _CondLet.get(), *sm, meta);
}

auto spp::asts::LocalVariableDestructureObjectAst::ExtractNames() const -> Vec<Shared<IdentifierAst>> {
  // Walk the nested bindings for variable names.
  IMPORT_UTILS;
  return destructure_utils::GetNestedBindingIdentifiers(Elems);
}

auto spp::asts::LocalVariableDestructureObjectAst::ExtractName() const -> Shared<IdentifierAst> {
  // No single identifier for destructured bindings.
  IMPORT_UTILS;
  return destructure_utils::UnmatchableSingleIdentifier(PosStart());
}

SPP_MOD_END
