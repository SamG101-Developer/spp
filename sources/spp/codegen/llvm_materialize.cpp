module;
#include <spp/macros.hpp>

module spp.codegen.LlvmMaterialize;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_fn;
import spp.utils.ice;
import spp.utils.types;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts::meta, CompilerMetaData);

auto spp::codegen::LlvmAddrOf(
  ExpressionAst &ast, ScopeManager &sm, CompilerMetaData &meta,
  LlvmCtx &ctx) -> llvm::Value* {
  // A spread's first element ("&..g()") makes what it is read
  // off, before its type is: the name is declared by its "let".
  // It is no borrow, as a tuple holds none, so is made once.
  if (IsRuntimeMemberAccess(ast)) { ast.Ast::Stage11_CodeGen(sm, meta, ctx); }

  // An expression that is already a borrow evaluates to the
  // address of what it borrows, so it is its own address:
  // this covers re-borrowing a borrowed variable, and the
  // forwarding calls ("x.fwd_ref()") that yield one. Note:
  // we don't enforce the borrow on the llvm type, because
  // Gen[&XXX] is valid, but not a borrow.
  if (ast.InferTypeRef(sm, meta).IsBorrowed()) {
    const auto borrow_val = ast.Stage11_CodeGen(sm, meta, ctx);
    return borrow_val;
  }

  return LlvmPlaceAddr(ast, sm, meta, ctx);
}

auto spp::codegen::LlvmPlaceAddr(
  ExpressionAst &ast, ScopeManager &sm, CompilerMetaData &meta,
  LlvmCtx &ctx) -> llvm::Value* {
  // "x@" names the value the borrow points at, so its address
  // is the pointer that "x" holds - not the address of "x"
  // itself, (the borrow)
  if (IsDeref(ast)) {
    return ast.To<PostfixExpressionAst>()->Lhs->Stage11_CodeGen(sm, meta, ctx);
  }

  // A member access generates the address of its own field,
  // which is the object a borrow of it points at. The symbol
  // lookup below cannot be used for one, because it resolves
  // to the head of the chain ("a" in "a.b").
  if (IsRuntimeMemberAccess(ast)) {
    return ast.To<PostfixExpressionAst>()->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>()->FieldPtr(
      sm, meta, ctx);
  }

  // A symbolic expression (a variable, or a static member
  // of a type or namespace) is already allocated somewhere.
  // A constant folded where it is used
  // ("cmp n: USize = k + 1_uz" in a generic "sup") has no
  // storage, and is materialised below like any other value.
  if (const auto sym = sm.CurrentScope->FindVarSymbolOutermost(ast).first;
    sym != nullptr and sym->LlvmInfo != nullptr and sym->LlvmInfo->Alloca != nullptr) {
    const auto llvm_alloca = sym->LlvmInfo->Alloca;
    SPP_ASSERT(llvm_alloca != nullptr and llvm_alloca->getType()->isPointerTy());

    // A "cmp" constant is a global, and a global belongs to
    // the one module that defines it - borrowing one from
    // another module has to go through that module's own
    // declaration of the symbol, the same way a load of one
    // does.
    if (const auto global_var = llvm::dyn_cast<llvm::GlobalVariable>(llvm_alloca); global_var != nullptr) {
      return GetOrAddGlobalIntoCurrentModule(*global_var, *ctx.Module);
    }
    return llvm_alloca;
  }

  // Anything else has no storage of its own, so it is
  // generated into a stack slot of its own.
  const auto value = ast.Stage11_CodeGen(sm, meta, ctx);
  SPP_ASSERT(value != nullptr);
  return LlvmEntrySpill(value, "materialized", ctx);
}
