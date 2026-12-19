module;
#include <spp/macros.hpp>

module spp.analyse.utils.async_utils;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.asts.closure_expression_capture_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.statement_ast;
import spp.asts.utils.ast_utils;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::asts, ClosureExpressionCaptureAst);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, StatementAst);

auto spp::analyse::utils::async_utils::CaptureOnce(
  Vec<Unique<ClosureExpressionCaptureAst>> &captures, Unique<IdentifierAst> &&name,
  Unique<ConventionAst> &&conv) -> void {
  // Strengthen an existing capture of the same variable, rather
  // than capturing it twice. Returns once found, as this is a
  // single name check.
  for (auto const &cap : captures) {
    if (cap->Val->As<IdentifierAst>()->NameId() != name->NameId()) { continue; }
    if (asts::ConvRank(FromPtr(conv.get())) > asts::ConvRank(FromPtr(cap->Conv.get()))) { cap->Conv = std::move(conv); }
    return;
  }

  // Otherwise, this is the first instance of the name in the
  // captures, so just add it, with the provided convention.
  captures.emplace_back(
    MakeUnique<ClosureExpressionCaptureAst>(std::move(conv), std::move(name)));
}

auto spp::analyse::utils::async_utils::CaptureBorrow(
  Unique<ExpressionAst> &place, ConventionAst const &conv, Scope const &scope, Vec<Unique<StatementAst>> &prelude,
  Vec<Unique<ClosureExpressionCaptureAst>> &captures, const std::size_t pos) -> void {
  // A temporary has no variable, so the closure owns it and
  // borrows that.
  const auto sym = scope.FindVarSymbolOutermost(*place).first;
  if (sym == nullptr) {
    CaptureOnce(captures, BindLocal(place, prelude, pos), nullptr);
    return;
  }

  // A static member resolves on its own. Otherwise, capture
  // the outermost variable under the borrow's convention.
  if (scope.FindVarSymbol(FromPtr(sym->Name.get())) != sym) { return; }
  CaptureOnce(
    captures, MakeUnique<IdentifierAst>(
      place->PosStart(), Str(sym->Name->Val)), AstClone(&conv));
}

auto spp::analyse::utils::async_utils::CaptureReceiver(
  PostfixExpressionAst &path, Opt<FunctionPrototypeAst const&> target,
  Scope const &scope, Vec<Unique<StatementAst>> &prelude,
  Vec<Unique<ClosureExpressionCaptureAst>> &captures,
  const std::size_t pos) -> void {
  // "&self" and "&mut self" borrow the receiver.
  const auto self_param = target.has_value()
    ? target->FnParamGroup->GetSelfParam()
    : nullptr;

  if (self_param != nullptr and self_param->Conv != nullptr) {
    CaptureBorrow(path.Lhs, *self_param->Conv, scope, prelude, captures, pos);
    return;
  }

  // "self" moves it. A static member needs nothing.
  const auto sym = scope.FindVarSymbolOutermost(*path.Lhs).first;
  if (sym != nullptr and scope.FindVarSymbol(FromPtr(sym->Name.get())) != sym) { return; }
  CaptureMoved(path.Lhs, prelude, captures, pos);
}

auto spp::analyse::utils::async_utils::CaptureMoved(
  Unique<ExpressionAst> &value, Vec<Unique<StatementAst>> &prelude,
  Vec<Unique<ClosureExpressionCaptureAst>> &captures, const std::size_t pos) -> void {
  if (const auto ident = value->To<IdentifierAst>(); ident != nullptr) {
    CaptureOnce(captures, AstClone(ident), nullptr);
    return;
  }
  CaptureOnce(captures, BindLocal(value, prelude, pos), nullptr);
}
