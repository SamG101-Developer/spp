module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.let_statement_initialized_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_resolution;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.asts.local_variable_destructure_attribute_binding_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, LocalVariableAst);
use_alias(spp::asts, LocalVariableDestructureAst);
use_alias(spp::asts, LocalVariableDestructureAttributeBindingAst);
use_alias(spp::asts, LocalVariableDestructureSkipMultipleArgumentsAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /**
   * The names a destructure binds, as the code after it sees them. "ExtractNames" gives an aliased binding by the
   * attribute it reads ("val" for "val as val1"), which is what matching the attributes needs, but two such bindings
   * of the one attribute ("Some(val as a), Some(val as b)") bind different names.
   * @param var The destructure (or single identifier) to walk.
   * @param out The bound names, appended to in binding order.
   */
  static auto CollectBoundNames(LocalVariableAst const &var, spp::Vec<IdentifierAst const*> &out) -> void;
}

auto spp::asts::CollectBoundNames(LocalVariableAst const &var, spp::Vec<IdentifierAst const*> &out) -> void {
  if (auto const *single = var.To<LocalVariableSingleIdentifierAst>(); single != nullptr) {
    out.emplace_back(single->Alias != nullptr ? single->Alias->Name.get() : single->Name.get());
  }
  else if (auto const *destructure = var.To<LocalVariableDestructureAst>(); destructure != nullptr) {
    for (auto const &elem : destructure->Elems) { CollectBoundNames(*elem, out); }
  }
  else if (auto const *attr = var.To<LocalVariableDestructureAttributeBindingAst>(); attr != nullptr) {
    CollectBoundNames(*attr->Val, out);
  }
  else if (auto const *rest = var.To<LocalVariableDestructureSkipMultipleArgumentsAst>();
    rest != nullptr and rest->Binding != nullptr) {
    CollectBoundNames(*rest->Binding, out);
  }
}

SPP_MOD_BEGIN
spp::asts::LetStatementInitializedAst::LetStatementInitializedAst(
  decltype(TokLet) &&tok_let,
  decltype(Var) &&var,
  decltype(Type) type,
  decltype(TokAssign) &&tok_assign,
  decltype(Val) &&val) :
  TokLet(std::move(tok_let)),
  Var(std::move(var)),
  Type(std::move(type)),
  TokAssign(std::move(tok_assign)),
  Val(std::move(val)) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokLet, SppTokenType::KW_LET, "let");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokAssign, SppTokenType::TK_ASSIGN, "=");
}

spp::asts::LetStatementInitializedAst::~LetStatementInitializedAst() = default;

auto spp::asts::LetStatementInitializedAst::PosStart() const -> std::size_t {
  // Use the "let" token.
  return TokLet->PosStart();
}

auto spp::asts::LetStatementInitializedAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Val->PosEnd();
}

auto spp::asts::LetStatementInitializedAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<LetStatementInitializedAst>(
    AstClone(TokLet),
    AstClone(Var),
    AstClone(Type),
    AstClone(TokAssign),
    AstClone(Val));
}

auto spp::asts::LetStatementInitializedAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokLet).append(" ");
  SPP_STRING_APPEND(Var);
  if (Type != nullptr) { SPP_STRING_APPEND_RAW(": "); }
  SPP_STRING_APPEND(Type).append(" ");
  SPP_STRING_APPEND(TokAssign).append(" ");
  SPP_STRING_APPEND(Val);
  SPP_STRING_END;
}

auto spp::asts::LetStatementInitializedAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // An explicit type can only be applied if the left-hand-side
  // is a single identifier.
  RaiseIf<SppInvalidLocalVariableTypeAnnotationError>(
    Type != nullptr and Var->To<LocalVariableSingleIdentifierAst>() == nullptr,
    ERR_ARGS(*Type, *Var));

  // Analyse the type if it has been given.
  auto type = Shared<TypeAst>();
  if (Type != nullptr) {
    // The variable holds a value of it.
    type = type_resolution::AnalyseWrittenType(*Type, sm, meta);
    common_errors::RequireHoldableByValue(*type, *type, "variable", *sm.CurrentScope, meta);
  }

  // Add the type into the return type overload resolver.
  const auto _meta_guard = MetaGuard(meta);
  meta.ReturnTypeOverloadResolverType = type != nullptr
    ? MakeShared<TypeRef>(TypeRef::Of(*type, *sm.CurrentScope))
    : nullptr;

  // The declared type is the value's target, set before the value
  // is analysed (as "ret" and an assignment set theirs): a "case"
  // takes its branches' type from it, and an array literal its
  // element type.
  meta.AssignmentTargetType = type;

  // Check the value is a valid expression type.
  Val->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequirePrimary(*Val, sm);
  meta.Facts->Slots.Set(
    *this, TypeRef::Of(*(type != nullptr ? type : Val->InferType(sm, meta)), *sm.CurrentScope));

  meta.AssignmentTarget = Var->ExtractName();

  // Ensure the value's type matches the type (if given),
  // including variant matching.
  if (type != nullptr) {
    const auto val_type = Val->InferType(sm, meta);
    if (not type_compare::Assignable(
      TypeRef::Of(*type, *sm.CurrentScope),
      TypeRef::Of(*val_type, *sm.CurrentScope),
      *sm.CurrentScope, *sm.CurrentScope)) {
      // Shown as written, with the type it resolved to beside it where they differ ("S32 (aka ...)").
      const auto resolved = TypeRef::Of(*type, *sm.CurrentScope).AstIn(*sm.CurrentScope);
      const auto shown = resolved != nullptr ? resolved->WithSourceSpanOf(*Type) : type;
      Raise<SppTypeMismatchError>(ERR_ARGS(*Type, *shown, *Val, *val_type));
    }

    // A function named as the value stands for the overload
    // the declared type asks for.
    fn_values::InstantiateFnValue(
      TypeRef::Of(*val_type, *sm.CurrentScope),
      TypeRef::Of(*type, *sm.CurrentScope), sm, meta);
  }

  // A destructure binds each name once. A repeat was bound
  // over the first silently, in a "let" and in a case pattern
  // (which lowers to one of these) alike.
  auto bound_names = Vec<IdentifierAst const*>();
  CollectBoundNames(*Var, bound_names);
  for (auto i = 0uz; i < bound_names.size(); ++i) {
    for (auto j = i + 1; j < bound_names.size(); ++j) {
      RaiseIf<SppIdentifierDuplicateError>(
        *bound_names[i] == *bound_names[j],
        ERR_ARGS(*bound_names[i], *bound_names[j], "destructure binding"));
    }
  }

  meta.LetStatementExplicitType = type;
  meta.LetStatementValue = Val.get();
  Var->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::LetStatementInitializedAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the variable's memory (which in turn checks the
  // value's memory - must be done this way for destructuring).
  const auto _meta_guard = MetaGuard(meta);
  meta.AssignmentTarget = Var->ExtractName();
  meta.LetStatementValue = Val.get();
  Var->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::LetStatementInitializedAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  return Stage11_CodeGenFrom(sm, meta, ctx, nullptr);
}

auto spp::asts::LetStatementInitializedAst::Stage11_CodeGenFrom(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx, llvm::Value *subject) -> llvm::Value* {
  // The variable binds the value, into storage of the type stage 7 settled on ("BodyFacts::Slots"). A part of an
  // instance's destructured parameter has none: it is copied from the template, not analysed again, and its storage is
  // its variable's type.
  const auto slot = meta.Facts->Slots.Find(*this);
  const auto _meta_guard = MetaGuard(meta);
  meta.AssignmentTarget = Var->ExtractName();
  meta.AssignmentTargetType = Type != nullptr and slot.has_value() ? slot->AstIn(*sm.CurrentScope) : Val->InferType(sm, meta);
  Var->Stage11_CodeGen(
    sm, meta, ctx, LocalInit{.Value = Val.get(), .Precomputed = subject, .Type = ToPtr(slot)});
  return nullptr;
}

auto spp::asts::LetStatementInitializedAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The value is resolved before the binding is declared (the
  // variable declares it once the value is done).
  Val->EvaluateCompTime(sm, meta);

  // Assign the comptime value to the variable.
  const auto _meta_guard = MetaGuard(meta);
  meta.AssignmentTarget = Var->ExtractName();
  meta.LetStatementValue = Val.get();
  Var->EvaluateCompTime(sm, meta);
}

auto spp::asts::LetStatementInitializedAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  // The variable is "Void" typed when its value is "!", so the
  // value is what is asked.
  return Val->Diverges(sm, meta);
}

SPP_MOD_END
