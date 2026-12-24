module;
#include <spp/macros.hpp>

module spp.analyse.utils.async_utils;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, ClosureExpressionAst);
use_alias(spp::asts, ClosureExpressionCaptureAst);
use_alias(spp::asts, ClosureExpressionCaptureGroupAst);
use_alias(spp::asts, ClosureExpressionParameterAndCaptureGroupAst);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionMutAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionCallArgumentPositionalAst);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, LiteralAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, StatementAst);
use_alias(spp::asts, TokenAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::lex, SppTokenType);

namespace spp::analyse::utils::async_utils {
  /// Whether "value" is a literal that names nothing. A tuple or an array may
  /// name locals, or hold a call.
  static auto IsPlainLiteral(ExpressionAst const &value) -> bool;

  /// The receiver of a method call ("a.b" of "a.b.read()"), else null.
  static auto ReceiverOf(PostfixExpressionAst const &call) -> Unique<ExpressionAst>*;
}

auto spp::analyse::utils::async_utils::IsPlainLiteral(ExpressionAst const &value) -> bool {
  return value.To<LiteralAst>() != nullptr
    and value.To<TupleLiteralAst>() == nullptr
    and value.To<ArrayLiteralExplicitElementsAst>() == nullptr
    and value.To<ArrayLiteralRepeatedElementAst>() == nullptr;
}

auto spp::analyse::utils::async_utils::ReceiverOf(PostfixExpressionAst const &call) -> Unique<ExpressionAst>* {
  return asts::IsRuntimeMemberAccess(*call.Lhs) ? &call.Lhs->As<PostfixExpressionAst>()->Lhs : nullptr;
}

SPP_MOD_BEGIN
spp::analyse::utils::async_utils::AsyncSpawn::AsyncSpawn(const std::size_t pos) :
  Pos(pos) {
}

spp::analyse::utils::async_utils::AsyncSpawn::~AsyncSpawn() = default;

auto spp::analyse::utils::async_utils::AsyncSpawn::BindTemporaryCallee(
  PostfixExpressionAst &call, Scope const &scope) -> void {
  if (auto *const receiver = ReceiverOf(call); receiver != nullptr) {
    if (scope.FindVarSymbolOutermost(**receiver).first == nullptr) { _CaptureMoved(*receiver); }
    return;
  }

  // A name is a variable or a function, and any other postfix
  // expression a static path.
  if (call.Lhs->To<IdentifierAst>() == nullptr and call.Lhs->To<PostfixExpressionAst>() == nullptr) {
    _CaptureMoved(call.Lhs);
  }
}

auto spp::analyse::utils::async_utils::AsyncSpawn::CaptureArg(
  FunctionCallArgumentAst &arg, Scope const &scope) -> void {
  if (arg.Conv != nullptr) { _CaptureBorrow(arg.Val, *arg.Conv, scope); }
  else if (not IsPlainLiteral(*arg.Val)) { _CaptureMoved(arg.Val); }
}

auto spp::analyse::utils::async_utils::AsyncSpawn::CaptureCallee(
  PostfixExpressionAst &call, PostfixExpressionOperatorFunctionCallAst const &typed,
  Scope const &scope) -> void {
  // A closure is captured the way its call uses it: a "FunMov" moved
  // in, a "FunMut" by "&mut" and a "FunRef" by "&", which the future
  // holds until it is awaited, as it does a borrowed argument (moved
  // in, a "FunMut" carried its "&mut" capture out of the frame: E85).
  // Capturing a module's function would consume a global.
  if (auto const *const name = call.Lhs->To<IdentifierAst>(); name != nullptr) {
    auto const *const sym = scope.FindVarSymbol(FromPtr(name));
    if (sym == nullptr or sym->ScopeDefinedIn == scope.GetParentModule()) { return; }
    const auto callee = typed.IndirectCallee();
    const auto tag = callee.has_value() ? callee->second : ConventionTag::MOV;
    auto conv = Unique<ConventionAst>();
    if (tag == ConventionTag::MUT) { conv = MakeUnique<ConventionMutAst>(nullptr, nullptr); }
    if (tag == ConventionTag::REF) { conv = MakeUnique<ConventionRefAst>(nullptr); }
    _Capture(AstClone(name), std::move(conv));
    return;
  }

  auto *const receiver = ReceiverOf(call);
  if (receiver == nullptr) { return; }

  // "&self" and "&mut self" borrow the receiver.
  auto const *const proto = typed.ResolvedProto();
  auto const *const self_param = proto != nullptr ? proto->FnParamGroup->GetSelfParam() : nullptr;
  if (self_param != nullptr and self_param->Conv != nullptr) {
    _CaptureBorrow(*receiver, *self_param->Conv, scope);
    return;
  }

  // "self" moves it. A static member needs nothing. One moved out of
  // a variable is bound before the arguments, as it is evaluated
  // before them.
  auto const *const sym = scope.FindVarSymbolOutermost(**receiver).first;
  if (sym != nullptr and scope.FindVarSymbol(FromPtr(sym->Name.get())) != sym) { return; }
  const auto bound = Locals.size();
  _CaptureMoved(*receiver);
  if (Locals.size() > bound) { std::rotate(Locals.begin(), Locals.end() - 1, Locals.end()); }
}

auto spp::analyse::utils::async_utils::AsyncSpawn::MayBind(
  PostfixExpressionAst const &call) const -> bool {
  auto const *const receiver = ReceiverOf(call);
  return not Locals.empty() or (receiver != nullptr and (*receiver)->To<IdentifierAst>() == nullptr);
}

auto spp::analyse::utils::async_utils::AsyncSpawn::Build(
  Shared<TypeAst> const &fut_type, Unique<ExpressionAst> &&call) -> Unique<PostfixExpressionAst> {
  const auto tok = [this](const SppTokenType type) {
    return TokenAst::NewEmpty(type, lex::TokToString(type), Pos);
  };

  // "|caps ..| call", with no "{}".
  auto params = MakeUnique<FunctionParameterGroupAst>(
    nullptr, Vec<Unique<FunctionParameterAst>>(), nullptr);
  auto caps = Captures.empty() ? nullptr : MakeUnique<ClosureExpressionCaptureGroupAst>(
    tok(SppTokenType::KW_CAPS), std::move(Captures));
  auto params_and_caps = MakeUnique<ClosureExpressionParameterAndCaptureGroupAst>(
    tok(SppTokenType::TK_VERTICAL_BAR), std::move(params), std::move(caps), tok(SppTokenType::TK_VERTICAL_BAR));
  auto closure = MakeUnique<ClosureExpressionAst>(
    nullptr, std::move(params_and_caps), nullptr, nullptr, std::move(call));
  closure->ForFuture = true;

  // "Fut[T]::spawn(closure)".
  auto spawn = MakeUnique<PostfixExpressionAst>(
    AstClone(fut_type), MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(
      nullptr, MakeUnique<IdentifierAst>(0uz, "spawn")));
  auto args = Vec<Unique<FunctionCallArgumentAst>>();
  args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(nullptr, nullptr, std::move(closure)));
  auto arg_group = MakeUnique<FunctionCallArgumentGroupAst>(
    tok(SppTokenType::TK_LEFT_PARENTHESIS), std::move(args), tok(SppTokenType::TK_RIGHT_PARENTHESIS));
  return MakeUnique<PostfixExpressionAst>(
    std::move(spawn), MakeUnique<PostfixExpressionOperatorFunctionCallAst>(nullptr, std::move(arg_group), nullptr));
}

auto spp::analyse::utils::async_utils::AsyncSpawn::_Capture(
  Unique<IdentifierAst> &&name, Unique<ConventionAst> &&conv) -> void {
  // Strengthen an existing capture of the same variable, rather
  // than capturing it twice.
  for (auto const &cap : Captures) {
    if (cap->Val->As<IdentifierAst>()->NameId() != name->NameId()) { continue; }
    if (asts::ConvRank(FromPtr(conv.get())) > asts::ConvRank(FromPtr(cap->Conv.get()))) { cap->Conv = std::move(conv); }
    return;
  }
  Captures.emplace_back(MakeUnique<ClosureExpressionCaptureAst>(std::move(conv), std::move(name)));
}

auto spp::analyse::utils::async_utils::AsyncSpawn::_CaptureBorrow(
  Unique<ExpressionAst> &place, ConventionAst const &conv, Scope const &scope) -> void {
  // A temporary has no variable, so the closure owns it and
  // borrows that.
  auto const *const sym = scope.FindVarSymbolOutermost(*place).first;
  if (sym == nullptr) {
    _Capture(BindLocal(place, Locals, Pos), nullptr);
    return;
  }

  // A static member resolves on its own. Otherwise, capture
  // the outermost variable under the borrow's convention.
  if (scope.FindVarSymbol(FromPtr(sym->Name.get())) != sym) { return; }
  _Capture(MakeUnique<IdentifierAst>(place->PosStart(), Str(sym->Name->Val)), AstClone(&conv));
}

auto spp::analyse::utils::async_utils::AsyncSpawn::_CaptureMoved(
  Unique<ExpressionAst> &value) -> void {
  auto const *const name = value->To<IdentifierAst>();
  _Capture(name != nullptr ? AstClone(name) : BindLocal(value, Locals, Pos), nullptr);
}

SPP_MOD_END
