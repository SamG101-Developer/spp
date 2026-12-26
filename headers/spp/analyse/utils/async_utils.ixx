module;
#include <spp/macros.hpp>

export module spp.analyse.utils.async_utils;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::utils::async_utils, struct AsyncSpawn);
use(spp::asts, struct Ast);
use(spp::asts, struct ClosureExpressionCaptureAst);
use(spp::asts, struct ConventionAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct StatementAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);

/// What "async <call>" becomes, as it is put together: the call runs in a
/// closure, on a task, so whatever it uses of the frame it is written in is
/// captured, and its temporaries are bound to locals the closure owns.
SPP_EXP_CLS struct spp::analyse::utils::async_utils::AsyncSpawn {
  /// The "let"s run before the closure is made, in order.
  Vec<Unique<StatementAst>> Locals;

  /// What the closure captures: a variable once, however many parts of the
  /// call use it.
  Vec<Unique<ClosureExpressionCaptureAst>> Captures;

  /// Where the "async" is, given to everything made for it.
  std::size_t Pos;

  explicit AsyncSpawn(std::size_t pos);

  ~AsyncSpawn();

  /// Bind what "call" is made through where it is a temporary: a method's
  /// receiver ("make().read()"), or the callable itself ("(pick())(1)"). The
  /// closure owns it however the call uses it, so this needs no types.
  auto BindTemporaryCallee(PostfixExpressionAst &call, Scope const &scope) -> void;

  /// Capture an argument: by its borrow, or moved in. A plain literal is left
  /// in the call.
  auto CaptureArg(FunctionCallArgumentAst &arg, Scope const &scope) -> void;

  /// Capture the variable "call" is made through, the way the call uses it,
  /// as "typed" (the same call, analysed) resolved it. A function of a module,
  /// or a static path ("Type::f"), is resolved by the closure's body.
  auto CaptureCallee(
    PostfixExpressionAst &call, PostfixExpressionOperatorFunctionCallAst const &typed,
    Scope const &scope, CompilerMetaData const &meta) -> void;

  /// Whether anything is, or may yet be, bound to a local: a receiver within a
  /// variable ("a.b" of "a.b.eat()") is, if "CaptureCallee" finds it moved.
  SPP_ATTR_NODISCARD auto MayBind(PostfixExpressionAst const &call) const -> bool;

  /// "Fut[T]::spawn(|caps ..| call)", not analysed, the closure made from
  /// "async_op" ("BodyFacts::MadeFrom"). Takes the captures.
  auto Build(
    Ast const &async_op, Shared<TypeAst> const &fut_type, Unique<ExpressionAst> &&call,
    CompilerMetaData const &meta) -> Unique<PostfixExpressionAst>;

private:
  /// Add a capture, or strengthen the variable's existing one, so "&a.b" and
  /// "&mut a.c" as arguments capture "&mut a".
  auto _Capture(Unique<IdentifierAst> &&name, Unique<ConventionAst> &&conv) -> void;

  /// Capture the outermost variable of "place" by "conv"; a temporary is bound
  /// to a local, which the closure owns and borrows from.
  auto _CaptureBorrow(Unique<ExpressionAst> &place, ConventionAst const &conv, Scope const &scope) -> void;

  /// Capture "value" by move: a bare name as itself, so the body reads the
  /// caller's own symbol (a move reports against the right variable), anything
  /// else bound to a local.
  auto _CaptureMoved(Unique<ExpressionAst> &value) -> void;
};
