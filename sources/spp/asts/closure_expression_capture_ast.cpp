module;
#include <spp/macros.hpp>

module spp.asts.closure_expression_capture_ast;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ClosureExpressionCaptureAst::ClosureExpressionCaptureAst(
  decltype(Conv) &&conv,
  decltype(Val) &&val) :
  FunctionCallArgumentPositionalAst(std::move(conv), nullptr, std::move(val)) {
}

spp::asts::ClosureExpressionCaptureAst::~ClosureExpressionCaptureAst() = default;

auto spp::asts::ClosureExpressionCaptureAst::ConsumesCapture(
  Scope const &scope) const -> bool {
  // A capture written as a borrow ("caps &x") lends; a copyable
  // value is copied in, so the outer variable and the closure each
  // have their own. Anything else, a borrow variable included, is
  // moved in ("TypeRef::IsCopy").
  if (Conv != nullptr) { return false; }
  const auto sym = scope.FindVarSymbol(FromPtr(Val->To<IdentifierAst>()));
  return sym == nullptr or sym->IsBorrow() or not sym->TypeRefIn(scope).IsCopy();
}

auto spp::asts::ClosureExpressionCaptureAst::PosStart() const -> std::size_t {
  // Use the convention or the value.
  return Conv ? Conv->PosStart() : Val->PosStart();
}

auto spp::asts::ClosureExpressionCaptureAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Val->PosEnd();
}

auto spp::asts::ClosureExpressionCaptureAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ClosureExpressionCaptureAst>(
    AstClone(Conv),
    AstClone(Val));
}

auto spp::asts::ClosureExpressionCaptureAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Conv);
  SPP_STRING_APPEND(Val);
  SPP_STRING_END;
}

SPP_MOD_END
