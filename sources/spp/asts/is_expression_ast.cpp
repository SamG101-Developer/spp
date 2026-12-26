module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.is_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.regions;
import spp.asts.ast;
import spp.asts.case_expression_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::IsExpressionAst::IsExpressionAst(
  decltype(Lhs) &&lhs,
  decltype(TokOp) &&tok_op,
  decltype(Rhs) &&rhs) :
  Lhs(std::move(lhs)),
  TokOp(std::move(tok_op)),
  Rhs(std::move(rhs)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokOp, lex::SppTokenType::KW_IS, "is");
}

spp::asts::IsExpressionAst::~IsExpressionAst() = default;

auto spp::asts::IsExpressionAst::PosStart() const -> std::size_t {
  // Use the lhs.
  return Lhs->PosStart();
}

auto spp::asts::IsExpressionAst::PosEnd() const -> std::size_t {
  // Use the rhs.
  return Rhs->PosEnd();
}

auto spp::asts::IsExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<IsExpressionAst>(
    AstClone(Lhs),
    AstClone(TokOp),
    AstClone(Rhs));
}

auto spp::asts::IsExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Lhs).append(" ");
  SPP_STRING_APPEND(TokOp).append(" ");
  SPP_STRING_APPEND(Rhs);
  SPP_STRING_END;
}

auto spp::asts::IsExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // The subject is owned by a place for as long as the bindings
  // viewing it last: a named one already is; anything else is
  // held by a hidden "$is" temporary, ending with the condition
  // it is in ("Scope::TemporaryHome").
  // The operands are left as written, so a clone is analysed again
  // from them ("HoistOnce" of a fold argument).
  auto subject = Unique<ExpressionAst>();
  auto first = Vec<Shared<LetStatementInitializedAst>>();
  if (auto hoisted = expr_utils::HoistOnce(*Lhs, "$is", sm, meta); hoisted.Let != nullptr) {
    first.emplace_back(std::move(hoisted.Let));
    subject = AstClone(hoisted.Name);
  }
  else { subject = AstClone(Lhs); }
  auto *const subject_root = sm.CurrentScope->FindVarSymbolOutermost(*subject).first;

  // Convert to a "case" destructure and analyse it.
  const auto match = Shared<CaseExpressionAst>(
    operator_desugaring::ConvertIsExprToCase(*this, std::move(subject), sm, meta));
  meta.Facts->Lowered.Set(*this, {match, std::move(first)});
  match->Stage7_AnalyseSemantics(sm, meta);

  // What the pattern binds, and the subject it narrows, hold where
  // it matched: what this "is" leads into declares them ("BodyFacts::Bound"),
  // nothing else. Nothing is declared where the "is" stands.
  auto bound = Vec<Shared<VariableSymbol>>();
  if (AstAs<InnerScopeAst<Unique<Ast>>>(sm.CurrentScope->AstNode) == nullptr) {
    const auto destructure_syms =
      sm.NewManagerIn(*match).ScopeOf(*match->Branches[0]).GetAllVarSymbols(true, true);
    for (auto const &x : destructure_syms) { bound.emplace_back(x->SharedFromThis<VariableSymbol>()); }

    // What an "is" binds is a view of the part of the subject it names
    // ("regions::IsView"): the subject's owner keeps owning it, so
    // nothing drops a binding, and using one uses that part of the
    // owner. A binding is the place it was read off ("o.<Some[T]>.val.a"
    // through the narrowed subject, itself a view), through to the
    // subject. One read off anything else stands for the whole.
    if (subject_root != nullptr) {
      auto bindings = Vec<VariableSymbol*>();
      for (auto const &x : destructure_syms) {
        if ((x->Kind != VariableKind::Local and x->Kind != VariableKind::Temporary) or x->IsBorrow()) { continue; }

        // A view names its subject's part but is generated as a copy of
        // it: written to or lent "&mut", it would change the copy (one
        // never dropped) and not the subject. Bind "&mut", or write
        // through the subject.
        RaiseIf<SppInvalidMutationError>(
          x->IsMutable, ERR_ARGS(*x->Name, *this, *x->Name, "\"is\" binding (a view of its subject)"));
        x->Kind = VariableKind::FlowNarrowing;
        bindings.emplace_back(x);
      }
      const auto reaches_subject = [&](VariableSymbol const *root) {
        while (root != nullptr and root != subject_root and regions::IsView(*root)) { root = root->ViewRoot; }
        return root == subject_root;
      };
      for (auto *const x : bindings) {
        if (not reaches_subject(x->ViewRoot)) {
          x->ViewRoot = subject_root;
          x->ViewSteps.clear();
        }
      }
    }
  }
  meta.Facts->Bound.Set(*this, std::move(bound));
}

auto spp::asts::IsExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &) -> TypeRef {
  // Always return a boolean type (successful or failed
  // match)
  using generate::common_types_precompiled::BOOL;
  return TypeRef::Of(*BOOL, *sm.CurrentScope);
}

SPP_MOD_END
