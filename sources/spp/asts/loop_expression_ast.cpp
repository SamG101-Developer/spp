module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.loop_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_join;
import spp.asts.boolean_literal_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.asts.loop_else_statement_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LoopExpressionAst::LoopExpressionAst(
  decltype(TokLoop) &&tok_loop,
  decltype(Body) &&body,
  decltype(ElseBlock) &&else_block) :
  TokLoop(std::move(tok_loop)),
  Body(std::move(body)),
  ElseBlock(std::move(else_block)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokLoop, lex::SppTokenType::KW_LOOP, "loop");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->Body);
}

spp::asts::LoopExpressionAst::~LoopExpressionAst() = default;

auto spp::asts::LoopExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  //
  IMPORT_UTILS;
  using generate::common_types_precompiled::VoidAt;

  // The type the loop's "exit"s and "else" agreed on ("TypeJoin", at stage 7): "!" when every one diverges. A loop
  // with no "exit" is "Void", and its "else" must be too.
  const auto agreed = meta.Facts->Exits.Find(*this);
  if (agreed.has_value() and agreed->Type != nullptr) {
    return agreed->Diverges
      ? generate::common_types_precompiled::NeverAt(PosStart())
      : agreed->Type;
  }
  if (ElseBlock != nullptr and not meta.IgnoreMissingElseBranchForInference) {
    const auto void_type = VoidAt(PosStart());
    auto tm = sm.NewManagerIn(*this);
    const auto else_type = ElseBlock->InferType(tm, meta);
    RaiseIf<SppTypeMismatchError>(
      not type_compare::Assignable(
        TypeRef::Of(*void_type, *sm.CurrentScope), TypeRef::Of(*else_type, *sm.CurrentScope),
        *sm.CurrentScope, *sm.CurrentScope),
      ERR_ARGS(*this, *void_type, *ElseBlock->Body->FinalMember(), *else_type));
  }
  return VoidAt(PosStart());
}

auto spp::asts::LoopExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The exit type, checked against the else block as written ("InferType"); when that is the type the exits agreed
  // on at stage 7, it is the one resolved then.
  const auto type = InferType(sm, meta);
  const auto agreed = meta.Facts->Exits.Find(*this);
  if (type != nullptr and agreed.has_value() and type == agreed->Type) { return *agreed->Ref; }
  return type != nullptr ? TypeRef::Of(*type, *sm.CurrentScope) : TypeRef();
}

SPP_MOD_END
