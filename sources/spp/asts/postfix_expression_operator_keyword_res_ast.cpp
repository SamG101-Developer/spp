module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_keyword_res_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_predicates;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorKeywordResAst::PostfixExpressionOperatorKeywordResAst(
  const lex::Token tok_dot,
  decltype(FnArgGroup) &&arg_group) :
  TokDot(tok_dot),
  FnArgGroup(std::move(arg_group)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->FnArgGroup);
}

spp::asts::PostfixExpressionOperatorKeywordResAst::~PostfixExpressionOperatorKeywordResAst() = default;

auto spp::asts::PostfixExpressionOperatorKeywordResAst::PosStart() const -> std::size_t {
  // Use the "." token.
  return TokDot != nullptr ? TokDot.PosStart() : 0;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::PosEnd() const -> std::size_t {
  // Use the argument group if it exists, otherwise use the "res" token.
  return FnArgGroup->PosEnd();
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<PostfixExpressionOperatorKeywordResAst>(
    TokDot,
    AstClone(FnArgGroup));
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(".");
  SPP_STRING_APPEND_RAW("res");
  SPP_STRING_APPEND(FnArgGroup);
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Check the left-hand-side is a generator type (for specific errors).
  const auto lhs = Lhs();
  const auto gen = marker_sups::FindGenSup(
    lhs->InferTypeRef(sm, meta), *sm.CurrentScope, *lhs, [&] { return lhs->InferType(sm, meta); },
    "resume expression");
  marker_sups::EnforceYieldTypeWithoutGenDone(gen, *sm.CurrentScope, *lhs, "resume expression");
  meta.Facts->Generators.Set(*this, gen);

  // Check the argument (send value) is valid, by passing it into the ".send" function call.
  meta.Facts->Lower(*this, {operator_desugaring::MapToMethodCall(
    *this, *Lhs(), PosStart(), "send", AstClone(FnArgGroup), sm, meta, true)});
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // The generator, when it is a named one. A borrow yielded by an
  // unnamed one cannot be resumed past, as nothing names it again.
  auto const *const lhs_name = Lhs()->To<IdentifierAst>();
  auto const *const gen = lhs_name != nullptr ? sm.CurrentScope->FindVarSymbolOutermost(*lhs_name).first : nullptr;
  if (gen != nullptr) { mem_utils::EndYields(*gen, *this, sm); }

  // Forward the memory check to the mapped function, which will check the arguments, and the function call.
  Ast::CheckMemory(sm, meta);
  if (gen == nullptr) { return; }
  const auto yield = marker_sups::GenYieldOf(meta.Facts->Generators.Of(*this));
  mem_utils::HoldYield(*gen, *Lhs(), yield, InferTypeRef(sm, meta), sm, meta);
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;
  // The generator's storage. The left-hand-side is not
  // necessarily a bare identifier - it can be a field, an
  // element, or a temporary - so it is resolved to an address
  // rather than to a symbol.
  const auto llvm_generator_addr = codegen::LlvmAddrOf(*Lhs(), sm, meta, ctx);

  // The handle is read from the generator's storage at every "res": it lowers to the handle itself ("Gen", "GenOnce",
  // a plain pointer, so the storage holds it directly) or carries it in its first field (a class superimposing one).
  // Read here, it dominates the use wherever the generator was made: in this function, in a "case" branch before the
  // merge, or by a caller ("loop item in self", a generator taken as "self").
  const auto lhs_ref = Lhs()->InferTypeRef(sm, meta);
  const auto llvm_handle_ptr = type_predicates::IsTypeGenerator(lhs_ref.WithoutConvention(), *sm.CurrentScope)
    ? llvm_generator_addr
    : codegen::EmitPartPtr(lhs_ref, llvm_generator_addr, 0, false, "gen.handle.slot", ctx);
  const auto llvm_handle = ctx.Builder.CreateLoad(ctx.Builder.getPtrTy(), llvm_handle_ptr, "gen.handle");

  auto const &gen_ref = meta.Facts->Generators.Of(*this);

  // The argument (if any) is sent. The receiver is an argument of the mapped
  // ".send()" call too, and is not one of these.
  const auto mapped_call = meta.Facts->Lowered.Of(*this).Node->As<PostfixExpressionAst>()->Op->As<PostfixExpressionOperatorFunctionCallAst>();
  auto const &args = mapped_call->Passed(meta).Args;
  const auto send_arg = genex::find_if(
    args, [&](auto const &x) { return not mapped_call->IsReceiverArg(*x, meta); });
  const auto send_value = [&] {
    return codegen::CoerceToSlot(
      (*send_arg)->CodeGen(sm, meta, ctx), marker_sups::GenSendOf(gen_ref, *sm.CurrentScope),
      (*send_arg)->InferTypeRef(sm, meta), sm, "gen.send.coerce", ctx);
  };
  // A "GenOnce" has no finished case, so what it resumes to is its yield.
  const auto res_ref = marker_sups::IsGenOnce(gen_ref, *sm.CurrentScope)
    ? marker_sups::GenYieldOf(gen_ref)
    : InferTypeRef(sm, meta);
  return codegen::EmitGenResume(
    llvm_handle, gen_ref, res_ref,
    send_arg != args.end() ? Opt<FuncRef<llvm::Value*()>>(send_value) : Nullopt, *this, sm, ctx);
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The "Yield" argument of what the mapped ".send()"
  // returns ("InferType").
  return TypeInferrableAst::InferTypeRef(sm, meta).Symbol->TypeArgRef("Yield");
}

SPP_MOD_END
