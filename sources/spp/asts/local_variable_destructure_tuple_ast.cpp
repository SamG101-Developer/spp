module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.local_variable_destructure_tuple_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.destructure_utils;
import spp.analyse.utils.type_predicates;
import spp.asts.expression_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.token_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LocalVariableDestructureTupleAst::LocalVariableDestructureTupleAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  LocalVariableDestructureAst(std::move(tok_l), std::move(elems), std::move(tok_r)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_PARENTHESIS, "(");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_PARENTHESIS, ")");
}

spp::asts::LocalVariableDestructureTupleAst::~LocalVariableDestructureTupleAst() = default;

auto spp::asts::LocalVariableDestructureTupleAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL->PosStart();
}

auto spp::asts::LocalVariableDestructureTupleAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR->PosEnd();
}

auto spp::asts::LocalVariableDestructureTupleAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<LocalVariableDestructureTupleAst>(
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  _CloneInto(*c);
  return c;
}

auto spp::asts::LocalVariableDestructureTupleAst::ToString() const -> Str {
  return _PatternString();
}

auto spp::asts::LocalVariableDestructureTupleAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // A tuple, whose length is its number of type arguments.
  const auto shape = destructure_utils::SequenceShape{
    .CheckAndCount = [&](ExpressionAst const &val, Shared<TypeAst> const &val_type) -> std::size_t {
      RaiseIf<SppVariableTupleDestructureTupleTypeMismatchError>(
        not type_predicates::IsTypeTuple(TypeRef::ForKindCheck(*val_type, *sm->CurrentScope), *sm->CurrentScope),
        ERR_ARGS(*this, val, *val_type));
      return TypeRef::Of(*val_type, *sm->CurrentScope).Symbol->TypeArgRefs().size();
    },
    .RaiseSizeMismatch = [&](const std::size_t lhs, ExpressionAst const &val, const std::size_t rhs) {
      Raise<SppVariableTupleDestructureTupleSizeMismatchError>(ERR_ARGS(*this, lhs, val, rhs));
    },
    .MakeRest = [](Vec<Unique<ExpressionAst>> &&elems) -> Unique<ExpressionAst> {
      return MakeUnique<TupleLiteralAst>(nullptr, std::move(elems), nullptr);
    }};
  destructure_utils::DestructureSequenceStage7(
    *this, Elems, shape, _TmpName, _NewAsts, _FromCasePattern, sm, meta);
}

SPP_MOD_END
