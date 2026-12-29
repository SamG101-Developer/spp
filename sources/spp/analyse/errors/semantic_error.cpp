module;
#include <spp/macros.hpp>

// Has to be done like this until MSVC supports P2591, allowing
// std::string and std::string_view to be concatenated.
#define INLINE_INFO(info)                                          \
    ((colex::fg_bright_yellow + colex::st_italic) + AsStr(info)    \
      + (colex::reset + colex::st_bold + colex::fg_bright_white))

#define INLINE_NOTE(info)                                          \
    ((colex::fg_bright_yellow + colex::st_italic) + AsStr(info)    \
      + (colex::reset + colex::st_bold + colex::fg_bright_cyan))

#define INLINE_HELP(info)                                          \
    ((colex::fg_bright_yellow + colex::st_italic) + AsStr(info)    \
      + (colex::reset + colex::st_bold + colex::fg_bright_red))

module spp.analyse.errors.semantic_error;
import spp.asts.annotation_ast;
import spp.asts.ast;
import spp.asts.binary_expression_ast;
import spp.asts.case_expression_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.class_prototype_ast;
import spp.asts.closure_expression_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.coroutine_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_array_ast;
import spp.asts.local_variable_destructure_object_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.local_variable_destructure_tuple_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.asts.module_prototype_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.utils.ice;
import colex;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, AnnotationAst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, TypeAst);

/// Rules for writing error messages.
///
/// How to write context / error lines:
/// - Names/symbols: declared, defined, introduced.
/// - Syntax constructs: starts here, begins here, here.
/// - References/borrows: used here, referenced here,
///
/// How to write note lines:
/// - Focus on the rule being violated.
/// - Neutral, not accusatory.
/// - Example: "Cannot mutate immutable variable" is better
///     than "Attempted to mutate immutable variable".
///
/// How to write help lines:
/// - Describe exactly what to do by token or keyword.

namespace spp::analyse::errors {
  namespace {
    /// The message lines for one not-yet-supported feature, in
    /// the order the error reads them.
    struct NotYetSupportedText {
      Str Ctx, Site, Note, Help;
    };
  }

  /// "InstantiatedFrom".
  static Ast const *instantiated_from = nullptr;

  /// Owned text for the `INLINE_*` macros. A function rather
  /// than `Str(...)` at the splice: the argument is as often
  /// a `Str` already, which `useless-cast` rejects.
  static auto AsStr(const StrView text) -> Str;

  /// Name a type for an error message. Allows for the written
  /// name, and its qualified type as an "aka": "S32 (aka
  /// std::num::sized_integer::SizedInteger[...])".
  static auto TypeForMessage(Ast const &ast) -> Str;

  /// A type as it would be written: "A or B" for a variant
  /// ("std::variant::Var[A, B]"), "dyn W" for a "dyn" type
  /// ("std::dynamic::Dyn[T=W]"), at any depth; any other type
  /// as it prints. Names stay qualified.
  static auto SugaredTypeText(TypeAst const &type) -> Str;

  /// "text" with each closure type's name ("$closure$<n>", which
  /// reads as noise) shown as "{closure: <its function type>}".
  static auto NameClosureTypes(Str text) -> Str;

  /// A type compactly, for a closure's signature: no namespaces or
  /// keyword names, tuples as "(A, B)", variants and "dyn" sugared
  /// as "SugaredTypeText" does.
  static auto ShortTypeText(TypeAst const &type) -> Str;

  /// Follow a call expression back to the ast that was actually
  /// written (not transformed). Postfix expressions move into
  /// the rhs to test for an mapped function call. Allows for the
  /// highlighting of the correct tokens in the error.
  static auto UnwrapFunctionCallAst(Ast const &ast) -> Ast const*;

  /// The text for every @c NotYetSupportedFeature. A function
  /// static so the colour constants are initialised first.
  static auto NotYetSupportedTexts() -> Map<NotYetSupportedFeature, NotYetSupportedText> const&;
}

/// [CHECKED]
auto spp::analyse::errors::AsStr(const StrView text) -> Str {
  return Str(text);
}

/// [CHECKED]
auto spp::analyse::errors::TypeForMessage(Ast const &ast) -> Str {
  // Stringify the ast; one that is not a type (an expression
  // some errors name in the same slot) is named as written.
  auto full = ast.ToString();
  const auto type = ast.To<TypeAst>();
  if (type == nullptr) { return full; }

  // Get the written text, ie how the type was written in the
  // source code, like "S32", and provide the written type
  // alongside the qualified type, if they are different.
  full = NameClosureTypes(SugaredTypeText(*type));
  auto const &written = type->WrittenText();
  if (written.empty() or written == full) { return full; }
  return written + " (aka " + full + ")";
}

auto spp::analyse::errors::NameClosureTypes(Str text) -> Str {
  // A closure type's name is "$closure" then a uid, "$<digits>".
  constexpr auto prefix = StrView("$closure$");
  for (auto at = text.find(prefix); at != Str::npos; at = text.find(prefix, at + 1)) {
    auto end = at + prefix.size();
    while (end < text.size() and std::isdigit(static_cast<unsigned char>(text[end]))) { ++end; }
    const auto fn_type = asts::ClosureExpressionAst::MockFnType(StrView(text).substr(at, end - at));
    if (fn_type == nullptr) { continue; }
    text.replace(at, end - at, "{closure: " + ShortTypeText(*fn_type) + "}");
  }
  return text;
}

auto spp::analyse::errors::ShortTypeText(TypeAst const &type) -> Str {
  const auto conv = type.GetConvention();
  const auto bare = conv != nullptr ? type.WithoutConvention() : nullptr;
  auto const &bare_type = bare != nullptr ? *bare : type;
  const auto parts = bare_type.TypeParts();
  auto args = Vec<Str>();
  if (auto const *last = parts.empty() ? nullptr : parts.back(); last != nullptr and last->GnArgGroup != nullptr) {
    for (auto const &arg : last->GnArgGroup->Args) {
      args.push_back(arg->IsTypeArg() ? ShortTypeText(*arg->TypeVal) : arg->CompVal.Get()->ToString());
    }
  }
  const auto join = [&](StrView sep) {
    auto joined = Str();
    for (auto const &[i, arg] : args | genex::views::enumerate) { joined += (i == 0 ? "" : Str(sep)) + arg; }
    return joined;
  };

  // The variant and "dyn" sugar, then the tuple's, then the type's own name and arguments.
  auto text = conv != nullptr ? conv->ToString() : Str();
  const auto name = parts.empty() ? bare_type.ToString() : parts.back()->Name;
  const auto ns = bare_type.NsParts();
  const auto in_ns = [&](StrView a, StrView b) {
    return ns.size() == 2 and ns[0]->ToString() == a and ns[1]->ToString() == b;
  };
  if (in_ns("std", "variant") and name == "Var") {
    return conv != nullptr ? text + "(" + join(" or ") + ")" : join(" or ");
  }
  if (in_ns("std", "dynamic") and name == "Dyn" and args.size() == 1) { return text + "dyn " + args[0]; }
  if (in_ns("std", "tuple") and name == "Tup") { return text + "(" + join(", ") + (args.size() == 1 ? ",)" : ")"); }
  return text + name + (args.empty() ? Str() : "[" + join(", ") + "]");
}

auto spp::analyse::errors::SugaredTypeText(TypeAst const &type) -> Str {
  // Only a type naming one of the two is rebuilt; any other prints as it always has. Diagnostics only, so the names are
  // read as text.
  auto plain = type.ToString();
  if (not plain.contains("std::variant::Var[") and not plain.contains("std::dynamic::Dyn[")) { return plain; }

  const auto conv = type.GetConvention();
  const auto conv_text = conv != nullptr ? conv->ToString() : Str();
  const auto bare = conv != nullptr ? type.WithoutConvention() : nullptr;
  auto const &bare_type = bare != nullptr ? *bare : type;
  const auto ns = bare_type.NsParts()
    | genex::views::transform([](auto const *part) { return part->ToString(); })
    | genex::to<Vec>();
  const auto parts = bare_type.TypeParts();
  const auto type_args = [](asts::TypeIdentifierAst const &part) {
    return part.GnArgGroup == nullptr ? Vec<asts::GenericArgumentAst*>() : part.GnArgGroup->GetTypeArgs();
  };

  // A variant reads as its members joined by "or"; a member that is a variant itself is bracketed, and so is the whole
  // when it is borrowed ("&(A or B)", not "&A or B", which is a variant of "&A").
  if (parts.size() == 1 and ns == Vec<Str>{"std", "variant"} and parts[0]->Name == "Var") {
    auto members = Vec<Str>();
    for (auto const *arg : type_args(*parts[0])) {
      auto member = SugaredTypeText(*arg->TypeVal);
      const auto nested = member.contains(" or ") and arg->TypeVal->GetConvention() == nullptr
        and not member.starts_with('(');
      members.push_back(nested ? "(" + member + ")" : std::move(member));
    }
    auto joined = Str();
    for (auto const &[i, member] : members | genex::views::enumerate) { joined += (i == 0 ? "" : " or ") + member; }
    return conv != nullptr ? conv_text + "(" + joined + ")" : joined;
  }

  // A "dyn" type reads as "dyn" and the type it is over, bracketed when that is a variant.
  if (parts.size() == 1 and ns == Vec<Str>{"std", "dynamic"} and parts[0]->Name == "Dyn") {
    const auto args = type_args(*parts[0]);
    if (args.size() == 1) {
      auto over = SugaredTypeText(*args[0]->TypeVal);
      if (over.contains(" or ") and not over.starts_with('(')) { over = "(" + over + ")"; }
      return conv_text + "dyn " + over;
    }
  }

  // Anything else holds one somewhere in its generic arguments: rebuilt part by part, each argument sugared.
  auto text = conv_text;
  for (auto const &name : ns) { text += name + "::"; }
  for (auto const &[i, part] : parts | genex::views::enumerate) {
    if (i > 0) { text += "::"; }
    text += part->Name;
    if (part->GnArgGroup == nullptr or part->GnArgGroup->Args.empty()) { continue; }
    text += "[";
    for (auto const &[j, arg] : part->GnArgGroup->Args | genex::views::enumerate) {
      if (j > 0) { text += ", "; }
      if (arg->KeywordName() != nullptr) { text += arg->KeywordName()->ToString() + "="; }
      text += arg->IsTypeArg() ? SugaredTypeText(*arg->TypeVal) : arg->CompVal.Get()->ToString();
    }
    text += "]";
  }
  return text;
}

/// [CHECKED]
auto spp::analyse::errors::UnwrapFunctionCallAst(Ast const &ast) -> Ast const* {
  // For function call asts that have a different source call,
  // recursively move into it: "S32::add(1, 2)" might have been
  // "1.add(2)".
  if (const auto fn_call = ast.To<PostfixExpressionOperatorFunctionCallAst>()) {
    return fn_call->Source.OriginalExpr != fn_call
      ? UnwrapFunctionCallAst(*fn_call->Source.OriginalExpr)
      : fn_call;
  }

  // For postfix expressions (whose rhs might be the function
  // call, move into the operator to get the original function
  // call that might exist.
  if (const auto pf = ast.To<PostfixExpressionAst>()) {
    return UnwrapFunctionCallAst(*pf->Op);
  }

  // Otherwise, just return the ast as-is (non-function-call
  // rhs of the postfix expression),
  return &ast;
}

/// [CHECKED]
auto spp::analyse::errors::NotYetSupportedTexts() -> Map<NotYetSupportedFeature, NotYetSupportedText> const& {
  static const auto texts = Map<NotYetSupportedFeature, NotYetSupportedText>{
    {
      NotYetSupportedFeature::NestedTypeBeforeSupScopes, {
        .Ctx = "Type named here",
        .Site = "Nested type not available this early",
        .Note = "A nested type is declared inside a " + INLINE_NOTE("sup") +
        " block, which only becomes part of its owner once superimposition scopes are attached - and that happens"
        " in the same pass that resolves the types written in a signature. Naming one here would need that pass"
        " split in two, which is not done yet.",
        .Help = "Name the type the alias resolves to, or move the use into a function body, where it does work."
      }
    },

    {
      NotYetSupportedFeature::CoroutineClosure, {
        .Ctx = "Closure defined here",
        .Site = "Coroutine closure not supported yet",
        .Note = "A " + INLINE_NOTE("cor") + " closure parses, but its body is generated as a plain function: the "
        "generator state a coroutine needs is only set up for " + INLINE_NOTE("cor") + " functions.",
        .Help = "Move the body into a " + INLINE_NOTE("cor") + " function and call that instead."
      }
    },
  };
  return texts;
}

SPP_MOD_BEGIN
auto spp::analyse::errors::ErrorInformation::Capture() -> bool {
  Formatter = spp::utils::errors::ErrorFormatter::Owning(FromPtr(Ast));
  if (Formatter == nullptr) {
    Quoted = spp::utils::errors::ErrorFormatter::WithoutSource(*Ast, Tag);
    return false;
  }
  Start = Ast->PosStart();
  Size = Ast->PosEnd() - Ast->PosStart();
  Span = Formatter->SpanOfAst(FromPtr(Ast));
  return true;
}

auto spp::analyse::errors::InstantiatedFrom() -> asts::Ast const* {
  return instantiated_from;
}

spp::analyse::errors::InstantiatedFromGuard::InstantiatedFromGuard(Opt<asts::Ast const&> site) :
  _Marked(instantiated_from == nullptr and site.has_value()) {
  if (_Marked) { instantiated_from = ToPtr(site); }
}

spp::analyse::errors::InstantiatedFromGuard::~InstantiatedFromGuard() {
  if (_Marked) { instantiated_from = nullptr; }
}

auto spp::analyse::errors::SemanticError::AddHeader(
  const std::size_t err_code, Str &&msg) -> void {
  // Add a header to the error.
  ErrorInfo.push_back({
    .Ast = static_cast<Ast const*>(nullptr),
    .Kind = ErrorInformationKind::HEADER,
    .Tag = std::move(msg),
    .Msg = "E" + std::to_string(err_code)
  });
}

auto spp::analyse::errors::SemanticError::AddErr(
  Ast const &ast, Str &&tag) -> void {
  // Add an error information entry for the given AST and tag.
  ErrorInfo.push_back({
    .Ast = UnwrapFunctionCallAst(ast),
    .Kind = ErrorInformationKind::ERROR,
    .Tag = std::move(tag),
    .Msg = ""_str
  });
}

auto spp::analyse::errors::SemanticError::AddErrExact(
  Ast const &ast, Str &&tag) -> void {
  // Add an error information entry for the given AST and tag,
  // without narrowing a call to its argument group.
  ErrorInfo.push_back({
    .Ast = &ast,
    .Kind = ErrorInformationKind::ERROR,
    .Tag = std::move(tag),
    .Msg = ""_str
  });
}

auto spp::analyse::errors::SemanticError::AddCtxForErr(
  Ast const &ast, Str &&tag) -> void {
  // Add a context information entry for the given AST and tag.
  ErrorInfo.push_back({
    .Ast = UnwrapFunctionCallAst(ast),
    .Kind = ErrorInformationKind::CONTEXT,
    .Tag = std::move(tag),
    .Msg = ""_str
  });
}

auto spp::analyse::errors::SemanticError::AddFooter(
  Str &&note, Str &&help) -> void {
  // Add a footer to the error with the given note and help
  // message.
  ErrorInfo.push_back({
    .Ast = static_cast<Ast const*>(nullptr),
    .Kind = ErrorInformationKind::FOOTER,
    .Tag = std::move(note),
    .Msg = std::move(help)
  });
}

auto spp::analyse::errors::SemanticError::_Render() const -> void {
  using namespace std::string_literals;
  auto messages = Vec<Str>();
  for (auto const &info : ErrorInfo) {
    switch (info.Kind) {
      case ErrorInformationKind::ERROR: {
        messages.emplace_back(info.Formatter != nullptr
          ? info.Formatter->ErrorRawPos(info.Start, info.Size, Str(info.Msg), Str(info.Tag))
          : info.Quoted);
        break;
      }
      case ErrorInformationKind::CONTEXT: {
        messages.emplace_back(info.Formatter != nullptr
          ? info.Formatter->ErrorRawPosMinimal(info.Start, info.Size, Str(info.Tag))
          : info.Quoted);
        break;
      }
      case ErrorInformationKind::HEADER: {
        messages.emplace_back((colex::fg_bright_white & colex::st_bold) + info.Msg + ": "s + info.Tag + "\n"s);
        break;
      }
      case ErrorInformationKind::FOOTER: {
        messages.emplace_back((colex::fg_bright_cyan & colex::st_bold) + "= Note: " + info.Tag + "\n"s +
          (colex::fg_bright_red & colex::st_bold) + "= Help: " + info.Msg + "\n"s);
        break;
      }
      case ErrorInformationKind::WRAPPED: {
        messages.emplace_back(info.Tag);
        break;
      }
      default:
        Ice(std::format("unhandled error information kind {}", static_cast<int>(info.Kind)));
    }
  }

  // Each per-overload sub-error consecutively beneath the main error.
  for (auto const &[i, msg] : SubErrors | genex::views::enumerate) {
    messages.emplace_back(Str(50, '-') + colex::st_underline + Str("\n\nCandidate ") + std::to_string(i + 1)
      + ":\n" + colex::reset + msg);
  }

  // Terminated with an explicit reset: the message is written in colour, so the console can go back to how it was
  // once s++ is done.
  FinalMessage = (messages | genex::views::join_with('\n') | genex::to<Str>()) + "\x1b[0m";
  Messages = std::move(messages);
}

auto spp::analyse::errors::SemanticError::AddWrapped(
  Str &&msg) -> void {
  // Add a wrapped error information entry.
  ErrorInfo.push_back({
    .Ast = static_cast<Ast const*>(nullptr),
    .Kind = ErrorInformationKind::WRAPPED,
    .Tag = std::move(msg),
    .Msg = ""_str
  });
}

spp::analyse::errors::SppInvalidPrimaryExpressionError::SppInvalidPrimaryExpressionError(
  Ast const &expr) {
  AddHeader(0, "Invalid Primary Expression Error");
  AddErr(expr, "Primary expression introduced here");
  AddFooter(
    "The current context requires a primary expression that is not a (non-zero) type or token ast.",
    "Change the expression to a different value expression.");
}

spp::analyse::errors::SppTypeMismatchError::SppTypeMismatchError(
  Ast const &lhs, Ast const &lhs_ty, Ast const &rhs, Ast const &rhs_ty) {
  AddHeader(1, "Type Mismatch Error");
  AddCtxForErr(lhs, "Expected type " + INLINE_INFO(TypeForMessage(lhs_ty)));
  AddErr(rhs, "Found type " + INLINE_INFO(TypeForMessage(rhs_ty)));

  if (lhs_ty.ToString().contains("$closure$") or rhs_ty.ToString().contains("$closure$")) {
    AddFooter(
      "The two types are not symbolically equal. A closure has a type of its own, which no other closure has, even\n"
      "one with the same signature.",
      "Declare the function type the closures are used as, for example \"let f: FunRef[(S32,), S32] = ..\", so each\n"
      "closure is converted into it.");
    return;
  }
  if (lhs_ty.ToString().starts_with('$') or rhs_ty.ToString().starts_with('$')) {
    AddFooter(
      "The two types are not symbolically equal. A function used as a value has a type of its own, which no other\n"
      "function has. One with a variadic parameter of one element type (\"..xs: S32\") fits no function type.",
      "Declare the function type the value is used as, for example \"let f: FunRef[(S32,), S32] = ..\", so each\n"
      "function is converted into it.");
    return;
  }
  AddFooter(
    "The two types are not symbolically equal.",
    "Change one of the expression to match the other's type. If using variant types, consider swapping the\n"
    "expressions, so the broader variant is on the left of the comparison.");
}

spp::analyse::errors::SppSecondClassBorrowViolationError::SppSecondClassBorrowViolationError(
  Ast const &expr, Ast const &type, const StrView ctx) {
  AddHeader(2, "Second-Class Borrow Violation Error");
  AddCtxForErr(type, "Second-class borrow type declared here");
  AddErr(expr, "Expression used here");
  AddFooter(
    "Second-class borrow types cannot be used in the " + INLINE_NOTE(ctx) + " context.",
    "Use a first-class type ensuring ownership in this context.");
}

spp::analyse::errors::SppCompTimeConstantError::SppCompTimeConstantError(
  Ast const &expr) {
  AddHeader(3, "SPP Compile-Time Constant Error");
  AddErr(expr, "Non compile-time expression defined here");
  AddFooter(
    "This expression must be a compile-time constant.",
    "Ensure the expression can be evaluated at compile time.");
}

spp::analyse::errors::SppCompTimeConstantError::SppCompTimeConstantError(
  Ast const &expr, Vec<Ast const*> const &asked_at) {
  AddHeader(3, "SPP Compile-Time Constant Error");
  for (auto const *const site : asked_at) { AddCtxForErr(*site, "This is needed first"); }
  AddErr(expr, "This needs its own value to be worked out");
  AddFooter(
    "What is worked out at compile time cannot depend on itself.",
    "Give one of the constants, functions or defaults here a value that does not need the others.");
}

spp::analyse::errors::SppInvalidMutationError::SppInvalidMutationError(
  Ast const &sym, Ast const &mutator, Ast const &initialization_location, const StrView extra) {
  AddHeader(4, "Invalid Mutation Error");
  AddCtxForErr(sym, "Symbol immutably defined here");
  AddCtxForErr(initialization_location, "Initialized here");
  AddErr(mutator, "Invalid mutation attempted here");
  AddFooter(
    "The symbol " + INLINE_NOTE(sym.ToString()) + " cannot be mutated because it's an " + INLINE_INFO(extra) + ".",
    "Declare the symbol as mutable or remove the mutation.");
}

spp::analyse::errors::SppUninitializedMemoryUseError::SppUninitializedMemoryUseError(
  Ast const &ast, Ast const &init_location, Ast const &move_location) {
  AddHeader(5, "Uninitialized Memory Use Error");
  AddCtxForErr(init_location, "Memory initialized here");
  AddCtxForErr(move_location, "Memory moved/uninitialized here");
  AddErr(ast, "Uninitialized memory used here");
  AddFooter(
    "This expression uses memory that is not initialized, or has been moved.",
    "Reinitialize the variable, or use a different variable.");
}

spp::analyse::errors::SppPartiallyInitializedMemoryUseError::SppPartiallyInitializedMemoryUseError(
  Ast const &ast, Ast const &, Ast const &partial_move_location) {
  AddHeader(6, "Partially Initialized Memory Use Error");
  AddCtxForErr(partial_move_location, "Partial memory move here");
  AddErr(ast, "Expression using partially initialized memory here");
  AddFooter(
    "This expression uses memory that is partially initialized.",
    "Fully initialize the symbol before using it.");
}

spp::analyse::errors::SppMoveFromBorrowedMemoryError::SppMoveFromBorrowedMemoryError(
  Ast const &ast, Ast const &, Ast const &borrow_location) {
  AddHeader(7, "Move From Borrowed Memory Error");
  AddCtxForErr(borrow_location, "Memory was borrowed here");
  AddErr(ast, "Expression attempting to move from borrowed memory");
  AddFooter(
    "This expression attempts to move from memory that is currently borrowed.",
    "Ensure the memory is not borrowed when moving from it, or clone it.");
}

spp::analyse::errors::SppInconsistentlyInitializedMemoryUseError::SppInconsistentlyInitializedMemoryUseError(
  Ast const &ast, Ast const &branch_1, Ast const &branch_2, const StrView what) {
  AddHeader(8, "Inconsistently Initialized Memory Use Error");
  AddCtxForErr(branch_1, "In this branch, the memory is " + INLINE_INFO(what));
  AddCtxForErr(branch_2, "In this branch, the memory is not " + INLINE_INFO(what));
  AddErr(ast, "Variable may not be " + INLINE_INFO(what));
  AddFooter(
    "This expression uses memory that is not consistently " + INLINE_NOTE(what) + " across all branches.",
    "Ensure the memory is " + INLINE_HELP(what) + " in all branches before use.");
}

spp::analyse::errors::SppInconsistentlyEscapingBorrows::SppInconsistentlyEscapingBorrows(
  Ast const &ast, Ast const &branch_1, Ast const &branch_2) {
  AddHeader(9, "SPP Inconsistently Escaping Borrows");
  AddCtxForErr(ast, "Expression using inconsistently escape-borrowed memory defined here");
  AddCtxForErr(branch_1, "In this branch, the memory escapingly borrowed");
  AddErr(branch_2, "In this branch, the memory is not escapingly borrowed");
  AddFooter(
    "This expression uses memory that is not consistently escapingly borrowed across all branches.",
    "Ensure the memory is consistently escapingly borrowed in all branches before use.");
}

spp::analyse::errors::SppMemberAccessNonIndexableError::SppMemberAccessNonIndexableError(
  Ast const &lhs, Ast const &lhs_type, Ast const &access_op) {
  AddHeader(10, "Member Access Non-Indexable Error");
  AddCtxForErr(lhs, "Type inferred as " + INLINE_INFO(TypeForMessage(lhs_type)));
  AddErr(access_op, "Member access operator introduced here");
  AddFooter(
    "The expression is not indexable, so member access cannot be performed.",
    "Ensure the left-hand side is an indexable type (e.g., array or tuple).");
}

spp::analyse::errors::SppMemberAccessOutOfBoundsError::SppMemberAccessOutOfBoundsError(
  Ast const &lhs, Ast const &, const std::size_t n, Ast const &access_op) {
  AddHeader(11, "Member Access Out Of Bounds Error");
  AddCtxForErr(lhs, "Type has " + INLINE_NOTE(std::to_string(n)) + " elements");
  AddErr(access_op, "Member access operator introduced here");
  AddFooter(
    "The member access is out of bounds for the given type.",
    "Ensure the accessed member exists within the bounds of the type");
}

spp::analyse::errors::SppCaseBranchElseNotLastError::SppCaseBranchElseNotLastError(
  Ast const &non_last_else_branch, Ast const &last_branch) {
  AddHeader(12, "Case Branch Else Not Last Error");
  AddCtxForErr(non_last_else_branch, "Non-last " + INLINE_INFO("else") + " branch defined here");
  AddErr(last_branch, "Last branch defined here");
  AddFooter(
    "The " + INLINE_NOTE("else") + " branch must be the last branch in a case expression.",
    "Move the " + INLINE_HELP("else") + " branch to be the last branch");
}

spp::analyse::errors::SppCaseBranchMissingElseError::SppCaseBranchMissingElseError(
  Ast const &case_expr, Ast const &last_branch) {
  AddHeader(13, "Case Branch Missing Else Error");
  AddCtxForErr(case_expr, "Case expression introduced here");
  AddErr(last_branch, "Last branch introduced here");
  AddFooter(
    "A case whose value is used must have an " + INLINE_NOTE("else") + " branch, or branches matching every value.",
    "Add an " + INLINE_HELP("else") + " branch to the case expression.");
}

spp::analyse::errors::SppIdentifierDuplicateError::SppIdentifierDuplicateError(
  Ast const &first_identifier, Ast const &duplicate_identifier, const StrView what) {
  AddHeader(14, "Identifier Duplicate Error");
  AddCtxForErr(first_identifier,
               "First " + INLINE_INFO(what) + " named " + INLINE_INFO(first_identifier.ToString()) +
               " defined here");
  AddErr(duplicate_identifier,
         "Duplicate " + INLINE_INFO(what) + " named " + INLINE_INFO(duplicate_identifier.ToString()) +
         " defined here");
  AddFooter(
    "This " + INLINE_NOTE(what) + " identifier has already been used.",
    "Rename or remove the duplicate identifier");
}

spp::analyse::errors::SppIdentifierDuplicateError::SppIdentifierDuplicateError(
  Ast const &duplicate_identifier, const StrView what, const bool is_import) {
  AddHeader(14, "Identifier Duplicate Error");
  AddErr(
    duplicate_identifier,
    "Duplicate " + INLINE_INFO(what) + " named " + INLINE_INFO(duplicate_identifier.ToString()) + " defined here");
  AddFooter(
    "The prelude already imports a " + INLINE_NOTE(what) + " with this name.",
    is_import
    ? "Remove this import; the name is already in scope"
    : "Rename this declaration; a prelude name cannot be shadowed");
}

spp::analyse::errors::SppRecursiveTypeError::SppRecursiveTypeError(
  Ast const &type, Ast const &recursion) {
  AddHeader(15, "Recursive Type Error");
  AddCtxForErr(type, "Type defined here");
  AddErr(recursion, "Recursive attribute introduced here");
  AddFooter(
    "This type contains an attribute that causes recursion.",
    "Remove the attribute, change the type, or use smart pointers to prevent the type recursion.");
}

spp::analyse::errors::SppGenericInstantiationDepthError::SppGenericInstantiationDepthError(
  Ast const &type) {
  AddHeader(109, "Generic Instantiation Depth Error");
  AddErr(type, "Generic instantiation nested too deeply here");
  AddFooter(
    "Instantiating this type keeps producing a more deeply nested one, so it never ends (polymorphic recursion).",
    "Break the cycle, for example by not naming the type inside its own generic arguments.");
}

spp::analyse::errors::SppFloatOutOfBoundsError::SppFloatOutOfBoundsError(
  Ast const &literal, const StrView value, const StrView lower, const StrView upper, const StrView what) {
  AddHeader(16, "Float Out Of Bounds Error");
  AddErr(literal, "Float introduced here with value " + INLINE_INFO(value));
  AddFooter(
    "The value of this float is out of bounds for the " + INLINE_NOTE(what) + " type.",
    "Ensure the value is within the range: " + INLINE_HELP("[") + INLINE_HELP(lower) + INLINE_HELP(", ") +
    INLINE_HELP(upper) + INLINE_HELP("]") + ".");
}

spp::analyse::errors::SppFloatNotFiniteError::SppFloatNotFiniteError(
  Ast const &site, const bool is_nan, const StrView what) {
  AddHeader(128, "Float Not Finite Error");
  AddErr(site, is_nan
    ? "Evaluates to a NaN here (an invalid operation)"
    : "Evaluates to an infinity here (a division by zero or an overflow)");
  AddFooter(
    "A compile-time " + INLINE_NOTE(what) + " is always finite, as a checked float operation's result is at run "
    "time.",
    "Compute it at run time, where " + INLINE_HELP("nan()") + ", " + INLINE_HELP("inf()") + " and the " +
    INLINE_HELP("*_ieee") + " forms make one on purpose.");
}

spp::analyse::errors::SppIntegerOutOfBoundsError::SppIntegerOutOfBoundsError(
  Ast const &literal, const StrView value, const StrView lower, const StrView upper, const StrView what) {
  AddHeader(17, "Integer Out Of Bounds Error");
  AddErr(literal, "Integer introduced here with value " + INLINE_INFO(value));
  AddFooter(
    "The value of this integer is out of bounds for the " + INLINE_NOTE(what) + " type.",
    "Ensure the value is within the range: " + INLINE_HELP("[") + INLINE_HELP(lower) + INLINE_HELP(", ") +
    INLINE_HELP(upper) + INLINE_HELP("]") + ".");
}

spp::analyse::errors::SppOrderInvalidError::SppOrderInvalidError(
  const StrView first_what, Ast const &first, const StrView second_what, Ast const &second) {
  AddHeader(18, "Order Invalid Error");
  AddCtxForErr(first, INLINE_INFO(first_what) + " defined here");
  AddErr(second, INLINE_INFO(second_what) + " defined here");
  AddFooter(
    "The order of these two asts is invalid.",
    "Switch the order of these asts.");
}

spp::analyse::errors::SppExpansionOfNonTupleError::SppExpansionOfNonTupleError(
  Ast const &unpack, Ast const &ast, Ast const &type) {
  AddHeader(19, "Expansion Of Non-Tuple Error");
  AddCtxForErr(ast, "Expression defined here with type " + INLINE_INFO(TypeForMessage(type)));
  AddErr(unpack, "Unpack operator defined here");
  AddFooter(
    "This expression is being expanded, but it is not of tuple type.",
    "Ensure the expression is of tuple type before expanding.");
}

spp::analyse::errors::SppMemoryOverlapUsageError::SppMemoryOverlapUsageError(
  Ast const &ast, Ast const &overlap_ast) {
  AddHeader(20, "Memory Overlap Usage Error");
  AddCtxForErr(ast, "Memory region used here");
  AddErr(overlap_ast, "Overlapping memory region used here");
  AddFooter(
    "This expression uses memory that overlaps with another memory region.",
    "Ensure the memory regions do not overlap.");
}

spp::analyse::errors::SppMultipleSelfParametersError::SppMultipleSelfParametersError(
  Ast const &first_self, Ast const &second_self) {
  AddHeader(21, "Multiple Self Parameters Error");
  AddCtxForErr(first_self, "First " + INLINE_INFO("self") + " parameter defined here");
  AddErr(second_self, "Second " + INLINE_INFO("self") + " parameter defined here");
  AddFooter(
    "A function cannot have multiple " + INLINE_NOTE("self") + " parameters.",
    "Remove the second " + INLINE_HELP("self") + " parameters.");
}

spp::analyse::errors::SppMultipleVariadicParametersError::SppMultipleVariadicParametersError(
  Ast const &first_variadic, Ast const &second_variadic) {
  AddHeader(22, "Multiple Variadic Parameters Error");
  AddCtxForErr(first_variadic, "First " + INLINE_INFO("variadic") + " parameter defined here");
  AddErr(second_variadic, "Second " + INLINE_INFO("variadic") + " parameter defined here");
  AddFooter(
    "A function cannot have multiple " + INLINE_NOTE("variadic") + " parameters.",
    "Remove one of the " + INLINE_HELP("variadic") + " parameters.");
}

spp::analyse::errors::SppFunctionPrototypeConflictError::SppFunctionPrototypeConflictError(
  Ast const &first_proto, Ast const &second_proto) {
  AddHeader(23, "Function Prototype Conflict Error");
  AddCtxForErr(first_proto, "First function prototype defined here");
  AddErr(second_proto, "Conflicting function prototype defined here");
  AddFooter(
    "These two function prototypes conflict with each other.",
    "Rename or modify one of the function prototypes' signature.");
}

spp::analyse::errors::SppFunctionSubroutineContainsGenExpressionError::SppFunctionSubroutineContainsGenExpressionError(
  Ast const &fun_tag, Ast const &gen_expr) {
  AddHeader(24, "Function Subroutine Contains Generator Expression Error");
  AddCtxForErr(fun_tag, "Subroutine defined here");
  AddErr(gen_expr, "Coroutine value generation introduced here");
  AddFooter(
    "A subroutine cannot contain a " + INLINE_NOTE("gen") + " expression.",
    "Remove the " + INLINE_HELP("gen") + " expression or change the subroutine to a coroutine, by replacing\n"
    "" + INLINE_HELP("fun") + " with " + INLINE_HELP("cor"));
}

spp::analyse::errors::SppYieldedTypeMismatchError::SppYieldedTypeMismatchError(
  Ast const &lhs, Ast const &lhs_ty, Ast const &rhs, Ast const &rhs_ty) {
  AddHeader(25, "Yielded Type Mismatch Error");
  AddCtxForErr(lhs, "Yielded type inferred as " + INLINE_INFO(TypeForMessage(lhs_ty)));
  AddErr(rhs, "Expected type inferred as " + INLINE_INFO(TypeForMessage(rhs_ty)));
  AddFooter(
    "The type of the yielded value does not match the expected type.",
    "Ensure the yielded value matches the expected type");
}

spp::analyse::errors::SppIdentifierUnknownError::SppIdentifierUnknownError(
  Ast const &name, const StrView what, Opt<Str> const &closest) {
  const auto extra = closest ? " (did you mean '" + *closest + "'?)" : "";
  AddHeader(26, "Identifier Unknown Error");
  AddErr(name, "Unknown " + INLINE_INFO(what) + " introduced here" + extra);
  AddFooter(
    "The " + INLINE_NOTE(what) + " of " + INLINE_NOTE(name.ToString()) + " is not defined in the current scope.",
    "Define the identifier or correct its name.");
}

spp::analyse::errors::SppSelfIdentifierInvalidContextError::SppSelfIdentifierInvalidContextError(
  Ast const &self) {
  AddHeader(27, "Self Identifier Invalid Context");
  AddErr(self, "Invalid " + INLINE_INFO("self") + " identifier introduced here");
  AddFooter(
    "The " + INLINE_NOTE("self") + " identifier can only be used in the context of a method.",
    "Ensure the " + INLINE_HELP("self") + " identifier is used in a valid context, or remove it.");
}

spp::analyse::errors::SppUnreachableCodeError::SppUnreachableCodeError(
  Ast const &member, Ast const &next_member) {
  AddHeader(28, "Unreachable Code Error");
  AddCtxForErr(member, "Terminating statement introduced here");
  AddErr(next_member, "Unreachable code here");
  AddFooter(
    "This code is unreachable due to preceding control flow statements.",
    "Remove the unreachable code, or the terminating statement.");
}

spp::analyse::errors::SppInvalidLocalVariableTypeAnnotationError::SppInvalidLocalVariableTypeAnnotationError(
  Ast const &type, Ast const &var) {
  AddHeader(29, "Invalid Local Variable Type Annotation Error");
  AddCtxForErr(var, "Variable introduced here");
  AddErr(type, "Invalid type annotation introduced here");
  AddFooter(
    "Type annotations can only be placed on single identifier local variables.",
    "Remove this type annotation.");
}

spp::analyse::errors::SppMultipleRestPatternsError::SppMultipleRestPatternsError(
  Ast const &var, Ast const &pattern_1, Ast const &pattern_2) {
  AddHeader(30, "Multiple Rest Patterns Error");
  AddCtxForErr(var, "Variable destructure introduced here");
  AddCtxForErr(pattern_1, "First rest pattern introduced here");
  AddErr(pattern_2, "Second rest pattern introduced here");
  AddFooter(
    "A destructure cannot contain multiple rest patterns.",
    "Remove one of the skip multi-arguments.");
}

spp::analyse::errors::SppVariableArrayDestructureArrayTypeMismatchError::SppVariableArrayDestructureArrayTypeMismatchError(
  Ast const &var, Ast const &val, Ast const &val_type) {
  AddHeader(31, "Variable Array Destructure Array Type Mismatch Error");
  AddCtxForErr(var, "Array destructure introduced here");
  AddErr(val, "Type inferred as " + INLINE_INFO(TypeForMessage(val_type)));
  AddFooter(
    "The type of the value being destructured is not an array.",
    "Change the target to an array, or change the destructure.");
}

spp::analyse::errors::SppVariableArrayDestructureArraySizeMismatchError::SppVariableArrayDestructureArraySizeMismatchError(
  Ast const &var, const std::size_t var_size, Ast const &val, const std::size_t val_size) {
  AddHeader(32, "Variable Array Destructure Array Size Mismatch Error");
  AddCtxForErr(var, "Array destructure introduced with " + INLINE_INFO(std::to_string(var_size)) + " elements");
  AddErr(val, "Array has " + INLINE_INFO(std::to_string(val_size)) + " elements");
  const auto extra = var_size < val_size ? ", or add the " + INLINE_HELP("..") + " rest pattern" : "";
  AddFooter(
    "The size of the array does not equal the size of the destructure pattern.",
    "Change the size of the destructure pattern" + extra + ".");
}

spp::analyse::errors::SppVariableTupleDestructureTupleTypeMismatchError::SppVariableTupleDestructureTupleTypeMismatchError(
  Ast const &var, Ast const &val, Ast const &val_type) {
  AddHeader(33, "Variable Tuple Destructure Tuple Type Mismatch Error");
  AddCtxForErr(var, "Tuple destructure introduced here");
  AddErr(val, "Type inferred as " + INLINE_INFO(TypeForMessage(val_type)));
  AddFooter(
    "The type of the value being destructured is not a tuple.",
    "Change the target to an tuple, or change the destructure.");
}

spp::analyse::errors::SppVariableTupleDestructureTupleSizeMismatchError::SppVariableTupleDestructureTupleSizeMismatchError(
  Ast const &var, const std::size_t var_size, Ast const &val, const std::size_t val_size) {
  AddHeader(34, "Variable Tuple Destructure Tuple Size Mismatch Error");
  AddCtxForErr(var, "Tuple destructure introduced with " + INLINE_INFO(std::to_string(var_size)) + " elements");
  AddErr(val, "Tuple has " + INLINE_INFO(std::to_string(val_size)) + " elements");
  const auto extra = var_size < val_size ? ", or add the " + INLINE_HELP("..") + " rest pattern" : "";
  AddFooter(
    "The size of the tuple does not equal the size of the destructure pattern.",
    "Change the size of the destructure pattern" + extra + ".");
}

spp::analyse::errors::SppAssignmentCountMismatchError::SppAssignmentCountMismatchError(
  Ast const &lhs, const std::size_t lhs_count, Ast const &rhs, const std::size_t rhs_count) {
  AddHeader(132, "Assignment Count Mismatch Error");
  AddCtxForErr(lhs, "Assigning to " + INLINE_INFO(std::to_string(lhs_count)) + " target(s)");
  AddErr(rhs, "Assigning " + INLINE_INFO(std::to_string(rhs_count)) + " value(s)");
  AddFooter(
    "A multiple assignment gives each target one value, so both sides need as many elements.",
    "Add or remove targets or values until the counts match.");
}

spp::analyse::errors::SppVariableObjectDestructureWithBoundRestPatternError::SppVariableObjectDestructureWithBoundRestPatternError(
  Ast const &var, Ast const &rest_pattern) {
  AddHeader(35, "Variable Object Destructure With Bound Rest Pattern Error");
  AddCtxForErr(var, "Object destructure introduced here");
  AddErr(rest_pattern, "Bound rest pattern introduced here");
  AddFooter(
    "An object destructure cannot contain a bound rest pattern.",
    "Remove the bound rest pattern from the destructure.");
}

spp::analyse::errors::SppPartialMoveOfDestructibleValueError::SppPartialMoveOfDestructibleValueError(
  Ast const &exit_point, Ast const &move, Ast const &destructor, const StrView type_name) {
  AddHeader(106, "Partial Move Of Destructible Value Error");
  AddCtxForErr(destructor, "" + INLINE_INFO(type_name) + " is destroyed here");
  AddCtxForErr(move, "Part taken out of it here");
  AddErr(exit_point, "Still missing that part here");
  AddFooter(
    "A type with a " + INLINE_NOTE("drop") + " method must be whole when it is destroyed, so a part moved out of one "
    "has to be put back before the value goes out of scope.",
    "Assign the part back, or destructure the whole value instead of taking it apart a piece at a time.");
}

spp::analyse::errors::SppExpressionNotBooleanError::SppExpressionNotBooleanError(
  Ast const &expr, Ast const &expr_type, const StrView what) {
  AddHeader(36, "Expression Not Boolean Error");
  AddErr(expr, "Type inferred as " + INLINE_INFO(TypeForMessage(expr_type)));
  AddFooter(
    "This expression must be an owned boolean to be used in a " + INLINE_NOTE(what) + " context.",
    "Change this expression to a boolean type expression, or take one out of a borrow with " + INLINE_HELP("@") + ".");
}

spp::analyse::errors::SppExpressionNotGeneratorError::SppExpressionNotGeneratorError(
  Ast const &expr, Ast const &expr_type, const StrView what) {
  AddHeader(37, "Expression Not Generator Error");
  AddErr(expr, "Expression inferred as " + INLINE_INFO(TypeForMessage(expr_type)));
  AddFooter(
    "This expression must be of generator type to be used in a " + INLINE_NOTE(what) + " context.",
    "Change the expression/type to a generator or a type that superimposes it.");
}

spp::analyse::errors::SppYieldTypeContainsGenDoneError::SppYieldTypeContainsGenDoneError(
  Ast const &expr, Ast const &yield_type, const StrView what) {
  AddHeader(110, "Yield Type Contains GenDone Error");
  AddErr(expr, "Generator yields " + INLINE_INFO(TypeForMessage(yield_type)));
  AddFooter(
    "Resuming a generator answers " + INLINE_NOTE("GenDone") + " once it has finished, so a yielded " +
    INLINE_NOTE("GenDone") + " could not be told apart from that in a " + INLINE_NOTE(what) + " context.",
    "Remove " + INLINE_HELP("GenDone") + " from the generator's yield type.");
}

spp::analyse::errors::SppExpressionNotTryError::SppExpressionNotTryError(
  Ast const &expr, Ast const &type) {
  AddHeader(48, "Expression Not Try Error");
  AddErr(expr, "Expression inferred as " + INLINE_INFO(TypeForMessage(type)));
  AddFooter(
    "This expression is used in an early return context, but its type is not a try type.",
    "Change the expression to have a try type.");
}

spp::analyse::errors::SppExpressionAmbiguousGeneratorError::SppExpressionAmbiguousGeneratorError(
  Ast const &expr, Ast const &expr_type, const StrView what) {
  AddHeader(38, "SPP Expression Ambiguous Generator Error");
  AddErr(expr, "Expression inferred as " + INLINE_INFO(TypeForMessage(expr_type)));
  AddFooter(
    "This expression has an ambiguous generator type in a " + INLINE_NOTE(what) + " context.",
    "Ensure the expression has a clear and unambiguous generator type (only superimpose one).");
}

spp::analyse::errors::SppExpressionAmbiguousTryError::SppExpressionAmbiguousTryError(
  Ast const &expr, Ast const &expr_type, const StrView what) {
  AddHeader(38, "SPP Expression Ambiguous Generator Error");
  AddErr(expr, "Expression inferred as " + INLINE_INFO(TypeForMessage(expr_type)));
  AddFooter(
    "This expression has an ambiguous generator type in a " + INLINE_NOTE(what) + " context.",
    "Ensure the expression has a clear and unambiguous generator type (only superimpose one).");
}

spp::analyse::errors::SppLoopTooManyControlFlowStatementsError::SppLoopTooManyControlFlowStatementsError(
  Ast const &tok_loop, Ast const &stmt, const std::size_t num_controls, const std::size_t loop_depth) {
  AddHeader(40, "Loop Too Many Control Flow Statements Error");
  if (loop_depth == 0) {
    AddErr(stmt, "Control flow statement defined here, outside of any loop");
  }
  else {
    AddCtxForErr(
      tok_loop, "Loop introduced here with at a depth of " + INLINE_INFO(std::to_string(loop_depth)) + " loops");
    AddErr(stmt, "Control flow statement defined here with " + INLINE_INFO(std::to_string(num_controls)) +
           " control flow statements");
  }
  AddFooter(
    "This loop contains too many control flow statements (exit/skip) for its depth.",
    "Reduce the number of control flow statements or increase the loop depth");
}

spp::analyse::errors::SppObjectInitializerMultipleAutofillArgumentsError::SppObjectInitializerMultipleAutofillArgumentsError(
  Ast const &arg1, Ast const &arg2) {
  AddHeader(41, "Object Initializer Multiple Autofill Arguments Error");
  AddCtxForErr(arg1, "First autofill argument introduced here");
  AddErr(arg2, "Second autofill argument introduced here");
  AddFooter(
    "An object initializer cannot contain multiple autofill arguments.",
    "Remove one of the autofill arguments.");
}

spp::analyse::errors::SppObjectInitializerInvalidArgumentError::SppObjectInitializerInvalidArgumentError(
  Ast const &arg) {
  AddHeader(42, "Object Initializer Invalid Argument Error");
  AddErr(arg, "Non-identifier shorthand argument defined here");
  AddFooter(
    "This argument in the object initializer is invalid.",
    "Shorthand arguments to object initializers must be variables whose identifier name matches a target\n"
    "attribute. Otherwise, use the keyword format " + INLINE_HELP("attr=value") + ".");
}

spp::analyse::errors::SppObjectInitializerVariantError::SppObjectInitializerVariantError(
  Ast const &type) {
  AddHeader(43, "Object Initializer Variant Error");
  AddCtxForErr(type, "Variant initialized here");
  AddFooter(
    "A variant type cannot be initialized.",
    "Use the layout: " + INLINE_HELP("let x: VariantType = InnerType()") + ".");
}

spp::analyse::errors::SppObjectInitializerZeroTypeError::SppObjectInitializerZeroTypeError(
  Ast const &initializer, Ast const &type) {
  AddHeader(115, "Object Initializer Zero Type Error");
  AddErr(initializer, "Zero type initialized here");
  AddFooter(
    "A zero type has exactly one value, which is written as the type's own name.",
    "Write " + INLINE_HELP(type.ToString()) + ", not " + INLINE_HELP(type.ToString() + "()") + ".");
}

spp::analyse::errors::SppObjectInitializerNullPointerError::SppObjectInitializerNullPointerError(
  Ast const &initializer, Str const &type, Str const &path) {
  AddHeader(139, "Object Initializer Null Pointer Error");
  AddErr(initializer, "Default-constructed here");
  const auto what = path.empty() ? Str("it") : "the " + INLINE_NOTE("NonNull") + " at " + INLINE_NOTE(path);
  AddFooter(
    INLINE_NOTE(type) + " cannot be default-constructed: " + what + " would be null, as a default construction (or "
    "an attribute left out) is filled with zero, and a null " + INLINE_NOTE("NonNull") + " is used or freed as a real "
    "pointer.",
    "Give the attribute a value, or build an array with " + INLINE_HELP("Arr::from_fn") + ".");
}

spp::analyse::errors::SppObjectInitializerGeneratorError::SppObjectInitializerGeneratorError(
  Ast const &type, Ast const &generator_type) {
  AddHeader(44, "Object Initializer Generator Error");
  AddCtxForErr(type, "Generator initialized here");
  AddFooter(
    "A generator cannot be initialized, because it superimposes " + INLINE_NOTE(TypeForMessage(generator_type)) +
    ". The "
    "value a generator names is the suspended state of a coroutine, and an object initializer has no such state to "
    "give, so the result could never be resumed.",
    "Produce this type from a " + INLINE_HELP("cor") + " that yields the values, rather than constructing it.");
}

spp::analyse::errors::SppAbstractTypeUseError::SppAbstractTypeUseError(
  Ast const &type, Ast const &unimplemented) {
  AddHeader(45, "Abstract Type Use Error");
  AddCtxForErr(unimplemented, "Abstract method defined here");
  AddErr(type, "Abstract type used here");
  AddFooter(
    "A type is abstract if it contains 1 or more non-overridden abstract methods. Abstract\n"
    "types have very restricted usages",
    "Implement the absent abstract method.");
}

spp::analyse::errors::SppUnsizedTypeByValueError::SppUnsizedTypeByValueError(
  Ast const &at, Ast const &held, const StrView what) {
  AddHeader(133, "Unsized Type By Value Error");
  AddErr(at, INLINE_INFO(what) + " holds " + INLINE_INFO(TypeForMessage(held)) + " by value here");
  AddFooter(
    "A " + INLINE_NOTE("dyn") + " type has no size of its own: the type of the value is only known at run time. It\n"
    "can only be reached through a pointer.",
    "Hold it behind a borrow (" + INLINE_HELP("&dyn W") + ") or a smart pointer (" + INLINE_HELP("Single[dyn W]") + ").");
}

spp::analyse::errors::SppDynFieldAccessError::SppDynFieldAccessError(
  Ast const &field, const StrView dyn_type) {
  AddHeader(134, "Dyn Field Access Error");
  AddErr(field, "Field read through " + INLINE_INFO(dyn_type) + " here");
  AddFooter(
    "Where a field is stored depends on the value's real type, which a " + INLINE_NOTE("dyn") + " type does not\n"
    "know: only methods can be called through one.",
    "Add a method returning the field, and call that.");
}

spp::analyse::errors::SppSmartPointerLayoutError::SppSmartPointerLayoutError(
  Ast const &annotation, Ast const &at, const StrView reason) {
  AddHeader(136, "Smart Pointer Layout Error");
  AddCtxForErr(annotation, "Smart pointer declared here");
  AddErr(at, Str(reason) + " here");
  AddFooter(
    "A " + INLINE_NOTE("!smart_pointer") + " class points at its first generic parameter " + INLINE_NOTE("T") +
    " through one attribute\nof type " + INLINE_NOTE("NonNull[T]") + ", and holds " + INLINE_NOTE("T") +
    " nowhere else, so a " + INLINE_NOTE("dyn") + " pointee changes only that attribute.",
    "Hold the value behind exactly one " + INLINE_HELP("NonNull[T]") + " attribute.");
}

spp::analyse::errors::SppDynCallNotDispatchableError::SppDynCallNotDispatchableError(
  Ast const &call, Ast const &cause, const StrView reason, const StrView dyn_type) {
  AddHeader(135, "Dyn Call Not Dispatchable Error");
  AddCtxForErr(cause, "Method " + Str(reason) + " here");
  if (auto const *const site = InstantiatedFrom(); site != nullptr) {
    AddCtxForErr(*site, "Instantiated here, making the call one through " + INLINE_INFO(dyn_type));
  }
  AddErr(call, "Called through " + INLINE_INFO(dyn_type) + " here");
  AddFooter(
    "A call through a " + INLINE_NOTE("dyn") + " type runs the real type's copy of the method, found at run time from\n"
    "a pointer to the value alone. A method that " + INLINE_NOTE(reason) + " cannot be called that way.",
    "Call it on the real type, or call another method that does not.");
}

spp::analyse::errors::SppArgumentNameInvalidError::SppArgumentNameInvalidError(
  Ast const &target, const StrView target_what, Ast const &source, const StrView source_what) {
  AddHeader(46, "Argument Name Invalid Error");
  AddCtxForErr(target, INLINE_INFO(target_what) + " introduced here");
  AddErr(source, INLINE_INFO(source_what) + " introduced here");
  AddFooter(
    "The name of the " + INLINE_NOTE(source_what) + " is invalid in the current context.",
    "Change the " + INLINE_HELP(source_what) + " to a name that is a " + INLINE_HELP(target_what) + ".");
}

spp::analyse::errors::SppArgumentMissingError::SppArgumentMissingError(
  Ast const &target, const StrView target_what, Ast const &source, const StrView source_what) {
  AddHeader(47, "Argument Missing Error");
  AddCtxForErr(target, "Missing " + INLINE_INFO(target_what) + " defined here");
  AddErr(source, "Existing " + INLINE_INFO(source_what) + " defined here");
  AddFooter(
    "A required argument is missing in the current context.",
    "Provide the missing argument.");
}

spp::analyse::errors::SppFunctionCallAbstractFunctionError::SppFunctionCallAbstractFunctionError(
  Ast const &proto, Ast const &call) {
  AddHeader(49, "SPP Function Call Abstract Function Error");
  AddCtxForErr(proto, "Abstract function prototype defined here");
  AddErr(call, "Function call defined here");
  AddFooter(
    "This function call attempts to call an abstract function, which is not allowed.",
    "Ensure the function being called is not abstract");
}

spp::analyse::errors::SppFunctionCallTooManyArgumentsError::SppFunctionCallTooManyArgumentsError(
  Ast const &proto, const std::size_t proto_proto_count, Ast const &call, const std::size_t call_arg_count) {
  AddHeader(50, "SPP Function Call Too Many Arguments Error");
  AddCtxForErr(
    proto, "Function prototype defined here with " + INLINE_INFO(std::to_string(proto_proto_count)) + " parameter(s)");
  AddErr(
    call, "Function call introduced here with " + INLINE_INFO(std::to_string(call_arg_count)) + " argument(s)");
  AddFooter(
    "This function call provides more arguments than the function prototype allows.",
    "Reduce the number of arguments in the function call to match the prototype.");
}

spp::analyse::errors::SppFunctionCallNoValidSignaturesError::SppFunctionCallNoValidSignaturesError(
  Ast const &call, const StrView sigs, const StrView attempted) {
  AddHeader(51, "Function Call No Valid Signatures Error");
  AddErr(call, "Function call defined here");
  AddFooter(
    "No valid signatures match this function call.\n\nAvailable signatures: " + INLINE_NOTE(sigs) + "\n\nAttempted " +
    INLINE_NOTE(attempted),
    "Adjust the arguments to match one of the available signatures. See candidates in more detail below.");
}

spp::analyse::errors::SppFunctionCallOverloadAmbiguousError::SppFunctionCallOverloadAmbiguousError(
  Ast const &call, const StrView sigs, const StrView attempted) {
  AddHeader(52, "Function Call Overload Ambiguous Error");
  AddErr(call, "Function call introduced here");
  AddFooter(
    "The function call is ambiguous between multiple overloads.\n\nAvailable signatures: " + INLINE_NOTE(sigs) +
    "\n\nAttempted: " + INLINE_NOTE(attempted),
    "Specify types or adjust arguments to resolve the ambiguity.");
}

spp::analyse::errors::SppMemberAccessStaticOperatorExpectedError::SppMemberAccessStaticOperatorExpectedError(
  Ast const &lhs, Ast const &access, const StrView what) {
  AddHeader(53, "Member Access Static Operator Expected Error");
  AddCtxForErr(lhs, "" + INLINE_INFO(what) + " identifier introduced here");
  AddErr(access, "Runtime member access operator " + INLINE_INFO(".") + " introduced here");
  AddFooter(
    "A static operator is required for " + INLINE_NOTE(what) + " member access.",
    "Use the " + INLINE_HELP("::") + " operator, or change the type to a value.");
}

spp::analyse::errors::SppMemberAccessRuntimeOperatorExpectedError::SppMemberAccessRuntimeOperatorExpectedError(
  Ast const &lhs, Ast const &access, const StrView what) {
  AddHeader(54, "Member Access Runtime Operator Expected Error");
  AddCtxForErr(lhs, "" + INLINE_INFO(what) + " identifier introduced here");
  AddErr(access, "Static member access operator " + INLINE_INFO("::") + " introduced here");
  AddFooter(
    "A runtime operator is required for " + INLINE_NOTE(what) + " member access.",
    "Use the " + INLINE_HELP(".") + " operator.");
}

spp::analyse::errors::SppGenericTypeInvalidUsageError::SppGenericTypeInvalidUsageError(
  Ast const &gen_name, Ast const &gen_val, const StrView what) {
  AddHeader(55, "Generic Type Invalid Usage Error");
  AddCtxForErr(gen_name, "Generic type defined here");
  AddErr(gen_val, "Generic value used in " + INLINE_INFO(what) + " context");
  AddFooter(
    "This generic type is used invalidly in the " + INLINE_NOTE(what) + " context.",
    "Correct the usage of the generic type.");
}

spp::analyse::errors::SppAmbiguousMemberAccessError::SppAmbiguousMemberAccessError(
  Ast const &found_field_1, Ast const &found_field_2, Ast const &field_access) {
  AddHeader(56, "Ambiguous Member Access Error");
  AddCtxForErr(found_field_1, "First matching field defined here");
  AddCtxForErr(found_field_2, "Second matching field defined here");
  AddErr(field_access, "Ambiguous member access defined here");
  AddFooter(
    "The member access is ambiguous due to multiple matching fields of equal subclass depth.",
    "Not supported at the moment.");
}

spp::analyse::errors::SppCoroutineContainsReturnStatementError::SppCoroutineContainsReturnStatementError(
  Ast const &fun_tag, Ast const &ret_stmt) {
  AddHeader(57, "Function Coroutine Contains Return Statement Error");
  AddCtxForErr(fun_tag, "Coroutine introduced here");
  AddErr(ret_stmt, "Return expression introduced here");
  AddFooter(
    "A coroutine cannot contain a return statement.",
    "Use " + INLINE_HELP("gen") + " expressions instead or change the function to a subroutine.");
}

spp::analyse::errors::SppFunctionSubroutineMissingReturnStatementError::SppFunctionSubroutineMissingReturnStatementError(
  Ast const &final_member, Ast const &return_type_definition, Ast const &return_type) {
  AddHeader(58, "Function Subroutine Missing Return Statement Error");
  AddCtxForErr(return_type_definition, "Return type introduced as " + INLINE_INFO(TypeForMessage(return_type)));
  AddErr(final_member, "Final member here");
  AddFooter(
    "This subroutine is missing a return statement for " + INLINE_NOTE(TypeForMessage(return_type)) + ".",
    "Add a return statement with an expression at the end of the subroutine.");
}

spp::analyse::errors::SppSuperimpositionCyclicExtensionError::SppSuperimpositionCyclicExtensionError(
  Ast const &first_extension, Ast const &second_extension) {
  AddHeader(59, "Superimposition Cyclic Extension Error");
  AddCtxForErr(first_extension, "First extension introduced here");
  AddErr(second_extension, "Second extension causing cycle introduced here");
  AddFooter(
    "This superimposition extension creates a cyclic dependency.",
    "Break the cycle by adjusting the extensions.");
}

spp::analyse::errors::SppShiftAmountOutOfBoundsError::SppShiftAmountOutOfBoundsError(
  Ast const &operation, Ast const &amount, const StrView type, const std::size_t width) {
  AddHeader(91, "Shift Amount Out Of Bounds Error");
  if (&amount != &operation) { AddCtxForErr(amount, "Shift amount introduced here"); }
  AddErr(operation, "Shift attempted here");
  const auto width_str = std::to_string(width);
  AddFooter(
    "Shifting by " + width_str + " or more discards every bit of a " + Str(type) +
    ", so the shift has no meaningful result.",
    "Use a shift amount in the range [0, " + width_str + ").");
}

spp::analyse::errors::SppDivisionByZeroError::SppDivisionByZeroError(
  Ast const &operation, Ast const &divisor) {
  AddHeader(90, "Division By Zero Error");
  if (&divisor != &operation) { AddCtxForErr(divisor, "Divisor evaluates to zero here"); }
  AddErr(operation, "Division attempted here");
  AddFooter(
    "Dividing by zero has no result to compute, so this operation has no value.",
    "Guard the divisor, or use a divisor that cannot be zero.");
}

spp::analyse::errors::SppTypeAliasCyclicError::SppTypeAliasCyclicError(
  Ast const &first_alias, Ast const &cyclic_alias) {
  AddHeader(89, "Type Alias Cyclic Error");
  AddCtxForErr(first_alias, "Alias chain starts here");
  AddErr(cyclic_alias, "Alias closing the cycle introduced here");
  AddFooter(
    "This alias resolves back to one it is already defined in terms of, so it names no real type.",
    "Break the cycle by pointing one of the aliases at a class.");
}

spp::analyse::errors::SppSuperimpositionDoubleExtensionError::SppSuperimpositionDoubleExtensionError(
  Ast const &first_extension, Ast const &second_extension) {
  AddHeader(60, "Superimposition Double Extension Error");
  AddCtxForErr(first_extension, "First extension introduced here");
  AddErr(second_extension, "Second extension causing duplication introduced here");
  AddFooter(
    "A type cannot superimpose the same type more than once.",
    "Remove one of the extensions or merge the blocks.");
}

spp::analyse::errors::SppSuperimpositionSelfExtensionError::SppSuperimpositionSelfExtensionError(
  Ast const &first_extension, Ast const &second_extension) {
  AddHeader(61, "Superimposition Self Extension Error");
  AddCtxForErr(first_extension, "Extension introduced here");
  AddErr(second_extension, "Equal typed super type extended here");
  AddFooter(
    "A type cannot extend itself in superimposition.",
    "Remove the self-extension or use a normal " + INLINE_HELP("sup") + " block.");
}

spp::analyse::errors::SppSuperimpositionCopyAndDropError::SppSuperimpositionCopyAndDropError(
  Ast const &type, Ast const &marker) {
  AddHeader(131, "Superimposition Copy And Drop Error");
  AddCtxForErr(type, "Copyable type here");
  AddErr(marker, "Destructor superimposed here");
  AddFooter(
    "Copying a value leaves the original in place, so each copy holds what the original holds; a destructor would "
    "release it once for every copy, and a copyable value is never dropped, so it would never run at all.",
    "Remove the \"Copy\" superimposition and move the value instead, or release what it holds without a destructor.");
}

spp::analyse::errors::SppSuperimpositionExternalMarkerExtensionError::SppSuperimpositionExternalMarkerExtensionError(
  Ast const &type, Ast const &marker) {
  AddHeader(111, "Superimposition External Marker Extension Error");
  AddCtxForErr(type, "Type superimposed over here");
  AddErr(marker, "Marker superimposed from outside its package here");
  AddFooter(
    "A marker decides how every value of a type is handled (copied, dropped, or forwarded to another type), so only "
    "the package declaring the type may superimpose one over it.",
    "Superimpose the marker where the type is declared, or wrap the type in one this package owns.");
}

spp::analyse::errors::SppSuperimpositionExtensionMethodInvalidError::SppSuperimpositionExtensionMethodInvalidError(
  Ast const &new_method, Ast const &super_class) {
  AddHeader(62, "Superimposition Extension Method Invalid Error");
  AddCtxForErr(super_class, "Super class extended here");
  AddErr(new_method, "Invalid extension method defined here");
  AddFooter(
    "This method does not exist on the super class.",
    "Remove or correct the invalid method.");
}

spp::analyse::errors::SppSuperimpositionExtensionNonVirtualMethodOverriddenError::SppSuperimpositionExtensionNonVirtualMethodOverriddenError(
  Ast const &new_method, Ast const &base_method, Ast const &super_class) {
  AddHeader(63, "Superimposition Extension Non-Virtual Method Overridden Error");
  AddCtxForErr(base_method, "Base non-virtual method of " + INLINE_INFO(TypeForMessage(super_class)) + " defined here");
  AddCtxForErr(super_class, "Super class extended here");
  AddErr(new_method, "Override of non-virtual method defined here");
  AddFooter(
    "Only a virtual method can be overridden, and only in an extension of the type that declares it: an override in "
    "another type's extension (" + INLINE_NOTE("sup C ext B") + " for a method " + INLINE_NOTE("A") +
    " declares) is no override of it.",
    "Override it in an extension of the type that declares it (" + INLINE_HELP("sup C ext A") +
    "), make that method virtual, or remove the override.");
}

spp::analyse::errors::SppSuperimpositionOptionalGenericParameterError::SppSuperimpositionOptionalGenericParameterError(
  Ast const &param) {
  AddHeader(64, "Superimposition Optional Generic Parameter Error");
  AddErr(param, "Optional generic parameter defined here");
  AddFooter(
    "Optional generic parameters are not allowed in superimposition.",
    "Make the parameter required or remove it.");
}

spp::analyse::errors::SppSuperimpositionUnconstrainedGenericParameterError::SppSuperimpositionUnconstrainedGenericParameterError(
  Ast const &param) {
  AddHeader(65, "Superimposition Unconstrained Generic Parameter Error");
  AddErr(param, "Unconstrained generic parameter defined here");
  AddFooter(
    "Generic parameters must be constrained in superimposition.",
    "Ensure the generic is being used by the type or supertype, otherwise remove it.");
}

spp::analyse::errors::SppSuperimpositionExtensionTypeStatementInvalidError::SppSuperimpositionExtensionTypeStatementInvalidError(
  Ast const &stmt, Ast const &super_class) {
  AddHeader(66, "Superimposition Extension Type Statement Invalid Error");
  AddCtxForErr(super_class, "Super class defined here");
  AddErr(stmt, "Invalid type statement defined here");
  AddFooter(
    "This type statement is invalid in the superimposition extension.",
    "Remove or correct the type statement.");
}

spp::analyse::errors::SppSuperimpositionExtensionCmpStatementInvalidError::SppSuperimpositionExtensionCmpStatementInvalidError(
  Ast const &stmt, Ast const &super_class) {
  AddHeader(67, "Superimposition Extension Cmp Statement Invalid Error");
  AddCtxForErr(super_class, "Super class defined here");
  AddErr(stmt, "Invalid cmp statement defined here");
  AddFooter(
    "This cmp statement is invalid in the superimposition extension.",
    "Remove or correct the cmp statement.");
}

spp::analyse::errors::SppAsyncTargetNotFunctionCallError::SppAsyncTargetNotFunctionCallError(
  Ast const &async_op, Ast const &rhs) {
  AddHeader(68, "Async Target Not Function Call Error");
  AddCtxForErr(async_op, "Async operator defined here");
  AddErr(rhs, "Target expression defined here");
  AddFooter(
    "The target of an async operation must be a function call.",
    "Change the target to a function call operation, or remove " + INLINE_HELP("async") + ".");
}

spp::analyse::errors::SppAwaitTargetNotFutureError::SppAwaitTargetNotFutureError(
  Ast const &await_op, Ast const &lhs, Ast const &type) {
  AddHeader(107, "Await Target Not Future Error");
  AddCtxForErr(await_op, "Await operator defined here");
  AddErr(lhs, "Expression inferred as " + INLINE_INFO(TypeForMessage(type)) + " defined here");
  AddFooter(
    "Only a future can be awaited; a future is what an " + INLINE_NOTE("async") + " call produces.",
    "Await the result of an " + INLINE_HELP("async") + " call, or remove " + INLINE_HELP("await") + ".");
}

spp::analyse::errors::SppInvalidDefaultValueError::SppInvalidDefaultValueError(
  Ast const &leaves) {
  AddHeader(108, "Invalid Default Value Error");
  AddErr(leaves, "This would leave the default value");
  AddFooter(
    "A default value is run by every call or object initializer that leaves it out, so it cannot leave the code that "
    "runs it: no " + INLINE_NOTE("ret") + ", " + INLINE_NOTE("gen") + " or " + INLINE_NOTE("?") + " outside a closure.",
    "Make the value the last expression of the default, or compute it in a function that the default calls.");
}

spp::analyse::errors::SppDereferenceNonBorrowedTypeError::SppDereferenceNonBorrowedTypeError(
  Ast const &tok_deref, Ast const &expr, Ast const &type) {
  AddHeader(69, "Dereference Non-Borrowed Type Error");
  AddCtxForErr(tok_deref, "Dereference operator introduced here");
  AddErr(expr, "Expression inferred as " + INLINE_INFO(TypeForMessage(type)) + " defined here");
  AddFooter(
    "Cannot dereference an expression of a non-borrowed type.",
    "Ensure the expression has a borrowable type (e.g., a reference).");
}

spp::analyse::errors::SppNonCopyableTypeError::SppNonCopyableTypeError(
  Ast const &ctx, Ast const &expr, Ast const &type) {
  AddHeader(70, "Invalid Expression Non-Copyable Type Error");
  AddCtxForErr(ctx, "Ast requires a copyable type");
  AddErr(expr, "Non-copyable underlying type " + INLINE_INFO(TypeForMessage(type)));
  AddFooter(
    "Cannot use a non-copyable type here.",
    "Change the expression or superimpose " + INLINE_HELP("Copy") + " over the type.");
}

spp::analyse::errors::SppGenericParameterConflictError::SppGenericParameterConflictError(
  Ast const &param, Ast const &first_infer, Ast const &second_infer) :
  SppGenericParameterConflictError(param, first_infer, second_infer, first_infer, second_infer) {
}

spp::analyse::errors::SppGenericParameterConflictError::SppGenericParameterConflictError(
  Ast const &param, Ast const &first_infer, Ast const &second_infer, Ast const &first_at, Ast const &second_at) {
  AddHeader(71, "Generic Parameter Inferred Conflict Inferred Error");
  AddCtxForErr(param, "Generic parameter defined here");
  AddCtxForErr(first_at, "Generic inferred as " + INLINE_INFO(TypeForMessage(first_infer)));
  AddErr(second_at, "Generic inferred as " + INLINE_INFO(TypeForMessage(second_infer)));
  AddFooter(
    "There is a conflict between inferred types for this generic parameter.",
    "Resolve the inference conflict.");
}

spp::analyse::errors::SppGenericParameterNotInferredError::SppGenericParameterNotInferredError(
  Ast const &param, Ast const &use) {
  AddHeader(72, "Generic Parameter Not Inferred Error");
  AddCtxForErr(param, "Generic parameter declared here");
  AddErr(use, "Generic parameter not inferred here");
  AddFooter(
    "The type for this generic parameter could not be inferred.",
    "Provide an explicit type argument for the generic parameter.");
}

spp::analyse::errors::SppDestructureGenericAmbiguousError::SppDestructureGenericAmbiguousError(
  Ast const &use, Ast const &subject_ty, Ast const &first, Ast const &second) {
  AddHeader(129, "Destructure Generic Ambiguous Error");
  AddErr(use, "Generic arguments ambiguous here, over a subject of type " + INLINE_INFO(TypeForMessage(subject_ty)));
  AddFooter(
    "The subject holds more than one member this pattern can name, including " + INLINE_NOTE(TypeForMessage(first)) +
    " and " + INLINE_NOTE(TypeForMessage(second)) + ".",
    "Write the generic arguments that pick one, for example " + INLINE_HELP(TypeForMessage(first)) + ".");
}

spp::analyse::errors::SppStaticCallReceiverAmbiguousError::SppStaticCallReceiverAmbiguousError(
  Ast const &receiver, Ast const &first, Ast const &second) {
  AddHeader(130, "Static Call Receiver Ambiguous Error");
  AddErr(receiver, "Generic arguments ambiguous here, as the call's arguments fit more than one of its blocks");
  AddFooter(
    "The call's arguments fit the method in more than one block of this class, including for " +
    INLINE_NOTE(TypeForMessage(first)) + " and " + INLINE_NOTE(TypeForMessage(second)) + ".",
    "Write the generic arguments that pick one, for example " + INLINE_HELP(TypeForMessage(first)) + ".");
}

spp::analyse::errors::SppGenericArgumentTooManyError::SppGenericArgumentTooManyError(
  Ast const &param, Ast const &owner, Ast const &arg) {
  AddHeader(73, "Generic Argument Too Many Error");
  AddCtxForErr(param, "Generic parameter defined here");
  AddCtxForErr(owner, "Owner defined here");
  AddErr(arg, "Extra generic argument defined here");
  AddFooter(
    "Too many generic arguments provided for this context.",
    "Remove the extra generic argument.");
}

spp::analyse::errors::SppMissingMainFunctionError::SppMissingMainFunctionError() {
  AddHeader(74, "Missing Main Function Error");
  AddFooter(
    "The module is missing a 'main' function, which is required as the entry point of the program.",
    "Define a 'main' function in the module");
}

spp::analyse::errors::SppBorrowLifetimeIncreaseError::SppBorrowLifetimeIncreaseError(
  Ast const &extension_ast, Ast const &lhs_init_definition, Ast const &rhs_borrow_definition) {
  AddHeader(76, "Borrow Lifetime Increase Error");
  AddCtxForErr(lhs_init_definition, "Left-hand side initialized here");
  AddCtxForErr(rhs_borrow_definition, "Right-hand side borrow here");
  AddErr(extension_ast, "Borrow lifetime extension defined here");
  AddFooter(
    "The borrow lifetime of the right-hand side exceeds that of the left-hand side.",
    "Ensure the borrow lifetime does not exceed the initialization lifetime.");
}

spp::analyse::errors::SppInvalidCompTimeOperationError::SppInvalidCompTimeOperationError(
  Ast const &ast) {
  AddHeader(77, "Invalid Comptime Operation Error");
  AddErr(ast, "Expression introduced here");
  AddFooter(
    "This expression cannot be evaluated at compile-time.",
    "Modify the expression/target to be compile-time compatible.");
}

spp::analyse::errors::SppGenericConstraintError::SppGenericConstraintError(
  Ast const &constraint, Ast const &concrete_type) {
  AddHeader(78, "Generic Constraint Error");
  AddCtxForErr(constraint, "Generic constraint introduced here as " + INLINE_INFO(TypeForMessage(constraint)));
  AddErr(concrete_type, "Concrete type provided here as " + INLINE_INFO(TypeForMessage(concrete_type)));
  AddFooter(
    "The concrete type does not satisfy the generic constraint.",
    "Ensure the concrete type meets all requirements of the generic constraint.");
}

spp::analyse::errors::SppGenericConstraintError::SppGenericConstraintError(
  Ast const &constraint, Ast const &at, Ast const &comp_value, Ast const &read_constraint) {
  AddHeader(78, "Generic Constraint Error");
  AddCtxForErr(constraint, "Generic constraint introduced here as " + INLINE_INFO(TypeForMessage(constraint)));
  AddErr(
    at, "Comp value provided here as " + INLINE_INFO(comp_value.ToString()) + "; the constraint folds to "
    + INLINE_INFO(read_constraint.ToString()) + ", which is false");
  AddFooter(
    "The comp value does not satisfy the generic constraint.",
    "Ensure the comp value meets every part of the generic constraint.");
}

spp::analyse::errors::SppGenericConstraintError::SppGenericConstraintError(
  Ast const &constraint, Ast const &at, Ast const &comp_value, Ast const &read_constraint, Ast const &enclosing) {
  AddHeader(78, "Generic Constraint Error");
  AddCtxForErr(constraint, "Generic constraint introduced here as " + INLINE_INFO(TypeForMessage(constraint)));
  AddCtxForErr(enclosing, "Enclosing generic parameter declared here");
  AddErr(
    at, "Comp value provided here as " + INLINE_INFO(comp_value.ToString()) + "; the constraint reads as "
    + INLINE_INFO(read_constraint.ToString()) + ", which the enclosing generic's constraints do not imply");
  AddFooter(
    "A generic must state what its uses of its own parameters need.",
    "Add " + INLINE_HELP(read_constraint.ToString()) + " to the enclosing generic parameter's constraint.");
}

spp::analyse::errors::SppAnnotationTargetNotAnAnnotationError::SppAnnotationTargetNotAnAnnotationError(
  Ast const &call_site, Ast const &target_definition) {
  AddHeader(79, "Annotation Target Not An Annotation Error");
  AddCtxForErr(target_definition, "Function defined here is missing " + INLINE_INFO("!annotation") + " tag");
  AddErr(call_site, "Calling annotation candidate " + INLINE_INFO(call_site.ToString()) + " here.");
  AddFooter(
    "This annotation cannot be applied because the target is not an annotation.",
    "Ensure the target function is defined with the '!annotation' tag.");
}

spp::analyse::errors::SppAnnotationTargetNotACmpFunctionError::SppAnnotationTargetNotACmpFunctionError(
  Ast const &annotation_marker, Ast const &non_function_ast) {
  AddHeader(80, "Annotation Not A Cmp Function Error");
  AddCtxForErr(non_function_ast, "Non-cmp-function defined here");
  AddErr(annotation_marker, "Annotation marker applied here");
  AddFooter(
    "This annotation cannot be applied because the target is not a cmp function.",
    "Ensure the annotation is applied to a cmp function.");
}

spp::analyse::errors::SppCalledAnnotationAppliedToInvalidAstError::SppCalledAnnotationAppliedToInvalidAstError(
  Ast const &invalid_ast, Ast const &annotation_call, Ast const &annotation_definition) {
  AddHeader(81, "Called Annotation Applied To Invalid Ast Error");
  AddCtxForErr(annotation_definition, "Annotation & possible targets defined here");
  AddCtxForErr(annotation_call, "Annotation applied here");
  AddErr(invalid_ast, "Invalid target of annotation used here");
  AddFooter(
    "Annotation targets must be satisfied by the AST they are applied to.",
    "Remove the annotation, or add the AST's type to the annotation's targets.");
}

spp::analyse::errors::SppUnitTestInvalidSignatureError::SppUnitTestInvalidSignatureError(
  Ast const &annotation, Ast const &fun_name, const StrView requirement) {
  AddHeader(92, "Unit Test Invalid Signature Error");
  AddCtxForErr(annotation, "Marked as a unit test here");
  AddErr(fun_name, "Unit test declared here");
  AddFooter(
    "A unit test is run by the test harness, which has nothing to pass it and nowhere to put a result, so it must be "
    + INLINE_NOTE("a plain 'fun' taking no parameters and returning 'Void'") + ". This one " + INLINE_NOTE(requirement)
    + ".",
    "Remove the " + INLINE_HELP("unit_test") + " annotation, or change the signature to " + INLINE_HELP(
      "fun name() -> Void") + ".");
}

spp::analyse::errors::SppFfiGenericParameterError::SppFfiGenericParameterError(
  Ast const &annotation, Ast const &generic_parameter, const StrView symbol) {
  AddHeader(101, "Ffi Generic Parameter Error");
  AddCtxForErr(annotation, "Bound to " + Str(symbol) + " here");
  AddErr(generic_parameter, "Generic parameter on an ffi function");
  AddFooter(
    "A c function has one prototype, so a binding for one has to have exactly one signature too. A generic parameter "
    "gives it more than one - " + INLINE_NOTE("f[T](x: T)") + " lowers differently for every " +
    INLINE_NOTE("T") + " it is called at - and only the first could be emitted under the symbol the linker resolves.",
    "Name the c type the binding actually takes, or declare one binding per c prototype, the way " +
    INLINE_NOTE("fcntl") + " is split into " + INLINE_NOTE("fcntl_get") + ", " + INLINE_NOTE("fcntl_set") + " and " +
    INLINE_NOTE("fcntl_lock") + ". A callable is taken as " + INLINE_NOTE("CClosure[Ts, R]") + ", the concrete pair c "
    "receives, which " + INLINE_NOTE("CClosure::from") + " makes from a closure.");
}

spp::analyse::errors::SppEmptyBodyRequiredError::SppEmptyBodyRequiredError(
  Ast const &annotation, Ast const &member, const StrView what, const StrView reason) {
  AddHeader(102, "Empty Body Required Error");
  AddCtxForErr(annotation, "Marked as " + Str(what) + " here");
  AddErr(member, "Written inside the body");
  const auto as_annotation = annotation.To<AnnotationAst>();
  auto marker = as_annotation != nullptr ? "!" + as_annotation->Name->ToString() : annotation.ToString();
  AddFooter(
    "The body of " + INLINE_NOTE(what) + " must be empty: " + Str(reason) + ".",
    "Empty the body, or remove the " + INLINE_HELP(std::move(marker)) + " annotation.");
}

spp::analyse::errors::SppUnitTestNotCallableError::SppUnitTestNotCallableError(
  Ast const &call_site, Ast const &annotation) {
  AddHeader(93, "Unit Test Not Callable Error");
  AddCtxForErr(annotation, "Marked as a unit test here");
  AddErr(call_site, "Called here");
  AddFooter(
    "A unit test is only ever entered by the test harness. Calling one from s++ code would run it as part of the "
    "program rather than as part of the suite.",
    "Move the shared code into an ordinary function and call that from both.");
}

spp::analyse::errors::SppInvalidBinaryFoldExpressionError::SppInvalidBinaryFoldExpressionError(
  Ast const &expr, Ast const &tup_type, const std::size_t tup_num_elems) {
  AddHeader(82, "Invalid Binary Fold Expression Error");
  AddCtxForErr(expr, "Fold operand expression inferred as: " + INLINE_INFO(TypeForMessage(tup_type)));
  AddErr(expr, "Fold expression has " + INLINE_INFO(std::to_string(tup_num_elems)) + " element(s)");
  AddFooter(
    "Binary fold expressions must operate on tuples of 2+ elements.",
    "Ensure the fold expression is applied to a tuple with 2 or more elements.");
}

spp::analyse::errors::SppAccessViolationError::SppAccessViolationError(
  Ast const &access_site, Ast const &symbol_definition, const StrView visibility, const StrView what) {
  AddHeader(83, "Access Violation Error");
  AddCtxForErr(symbol_definition,
               INLINE_INFO(what) + " defined here with '" + INLINE_INFO(visibility) + "' visibility");
  AddErr(access_site, "Illegal access to " + INLINE_INFO(what) + " here");
  AddFooter(
    "The symbol '" + INLINE_NOTE(symbol_definition.ToString()) + "' has '" + INLINE_NOTE(visibility) +
    "' visibility and cannot be accessed from this context.",
    "Move the access inside the appropriate type/module scope, or increase the symbol's visibility.");
}

spp::analyse::errors::SppImportNotExportedError::SppImportNotExportedError(
  Ast const &access_site, Ast const &imported_as, const StrView defined_as, const StrView what) {
  AddHeader(140, "Import Not Exported Error");
  AddCtxForErr(imported_as, INLINE_INFO(what) + " imported into its module by a 'use' here");
  AddErr(access_site, "Imported " + INLINE_INFO(what) + " named from another module here");
  AddFooter(
    "A 'use' brings a symbol into its own module only: it is private there, and is not re-exported.",
    "Import it from the module that defines it: 'use " + INLINE_NOTE(defined_as) + "'.");
}

spp::analyse::errors::SppAnnotationOnUseStatementError::SppAnnotationOnUseStatementError(
  Ast const &annotation, Ast const &use_stmt) {
  AddHeader(141, "Annotation On Use Statement Error");
  AddCtxForErr(use_stmt, "'use' statement here");
  AddErr(annotation, "Annotation applied to a 'use' here");
  AddFooter(
    "A 'use' takes no annotation but '!cfg': what it imports is always private to its module.",
    "Remove the annotation; to share the symbol, other modules import it from where it is defined.");
}

spp::analyse::errors::SppFunctionOverloadVisibilityMismatchError::SppFunctionOverloadVisibilityMismatchError(
  Ast const &first, const StrView first_visibility, Ast const &second, const StrView second_visibility) {
  AddHeader(84, "Function Overload Visibility Mismatch Error");
  AddCtxForErr(first, "This overload is " + INLINE_INFO(first_visibility));
  AddErr(second, "This overload of the same function is " + INLINE_INFO(second_visibility));
  AddFooter(
    "All overloads of a function must have the same visibility: private, where none is written.",
    "Ensure every overload of this function uses the same visibility modifier.");
}

spp::analyse::errors::SppMovingEscapingBorrowedMemoryError::SppMovingEscapingBorrowedMemoryError(
  Ast const &container, Ast const &where_moved) {
  AddHeader(85, "Moving Escaping Borrow Memory Error");
  AddCtxForErr(container, "Escaping borrow contained by this symbol");
  AddErr(where_moved, "Attempted to move underlying value here");
  AddFooter(
    "Non-copyable values that are borrowed with an escaping context cannot be moved from.",
    "Remove the move operation, make the type copyable, or restructure your borrows");
}

spp::analyse::errors::SppMovingCompTimeConstantMemoryError::SppMovingCompTimeConstantMemoryError(
  Ast const &ast, Ast const &move_location) {
  AddHeader(86, "Moving Compile-Time Constant Memory Error");
  AddCtxForErr(ast, "Compile-time constant defined here");
  AddErr(move_location, "Attempted to move compile-time constant here");
  AddFooter(
    "Compile-time constants cannot be moved from.",
    "Remove the move operation or ensure the value is not a compile-time constant.");
}

spp::analyse::errors::SppHigherOrderGenericsNotSupportedError::SppHigherOrderGenericsNotSupportedError(
  Ast const &ast, Ast const &generic_arg_group) {
  AddHeader(87, "Higher-Order Generics Not Supported Error");
  AddCtxForErr(ast, "Generic type used here");
  AddErr(generic_arg_group, "Generic argument group defined here");
  AddFooter(
    "Higher-order generics are not yet supported.",
    "Remove the generic argument group from the generic type.");
}

spp::analyse::errors::SppGeneratedCodeError::SppGeneratedCodeError(
  Ast const &ast, Str &&wrapped_error) {
  AddHeader(1001, "Generated Code Error");
  AddWrapped(std::move(wrapped_error));
  AddErr(ast, "Generated code expanded from here");
  AddFooter(
    "An error occurred in generated code.",
    "Refer to the wrapped error.");
}

spp::analyse::errors::SppCharLiteralOutOfBoundsError::SppCharLiteralOutOfBoundsError(
  Ast const &literal, const std::uint32_t code_point) {
  AddHeader(88, "Char Literal Out Of Bounds Error");
  AddErr(
    literal, "Byte-prefixed char literal introduced here with code point " + INLINE_INFO(std::to_string(code_point)));
  AddFooter(
    "A byte-prefixed char literal (" + INLINE_NOTE("b'...'") + ") must decode to a single byte, but this one decodes "
    "to a Unicode code point outside " + INLINE_NOTE("0..255") + ".",
    "Remove the " + INLINE_HELP("b") + " byte-prefix, or use a character whose code point fits in a single byte.");
}

spp::analyse::errors::SppCharLiteralLengthError::SppCharLiteralLengthError(
  Ast const &literal) {
  AddHeader(112, "Char Literal Length Error");
  AddErr(literal, "Char literal introduced here");
  AddFooter(
    "A char literal holds exactly one character: one escape sequence or one Unicode scalar value.",
    "Use a string literal for more than one character.");
}

spp::analyse::errors::SppDefaultValueNamesParameterError::SppDefaultValueNamesParameterError(
  Ast const &identifier) {
  AddHeader(113, "Default Value Names Parameter Error");
  AddErr(identifier, "Parameter named in a default value here");
  AddFooter(
    "A default value is copied into every call that leaves it out, where a name means whatever the caller has under "
    "it, so a default cannot name another parameter of the same function.",
    "Make the parameter required, or overload the function without it.");
}

spp::analyse::errors::SppDefaultValueTakesItselfError::SppDefaultValueTakesItselfError(
  Ast const &written, Vec<Ast const*> const &through) {
  AddHeader(145, "Default Value Takes Itself Error");
  for (auto const *const other : through) { AddCtxForErr(*other, "It takes this default"); }
  AddErr(written, "This default value takes itself");
  AddFooter(
    "A default value is worked out by every call or object initializer that leaves it out. This one leaves itself out, "
    "so it would never end.",
    "Give the value where it is left out here, or write a default that does not need it.");
}

spp::analyse::errors::SppPatternGuardMovesValueError::SppPatternGuardMovesValueError(
  Ast const &guard, Ast const &symbol_definition) {
  AddHeader(114, "Pattern Guard Moves Value Error");
  AddCtxForErr(symbol_definition, "Value introduced here");
  AddErr(guard, "Value moved by this pattern guard");
  AddFooter(
    "A pattern's binding is still a part of the \"case\" subject until its branch is taken, and the next branch "
    "matches the subject whole when the guard answers false.",
    "Borrow the binding in the guard, or move it inside the branch body instead.");
}

spp::analyse::errors::SppCaseBranchUnreachableError::SppCaseBranchUnreachableError(
  Ast const &branch, Ast const &covering_branch) {
  AddHeader(116, "Case Branch Unreachable Error");
  AddCtxForErr(covering_branch, "Everything the branch matches is matched by here");
  AddErr(branch, "Branch can never match");
  AddFooter(
    "A branch matching only what earlier branches already match (after an " + INLINE_NOTE("else") + ", a pattern "
    "that cannot fail, every member of a variant, or the same pattern again) is never reached.",
    "Remove the branch.");
}

spp::analyse::errors::SppLoopMissingElseError::SppLoopMissingElseError(
  Ast const &loop, Ast const &exit_value) {
  AddHeader(117, "Loop Missing Else Error");
  AddCtxForErr(exit_value, "Loop value given here");
  AddErr(loop, "Loop with no else block introduced here");
  AddFooter(
    "A loop whose " + INLINE_NOTE("exit") + " gives a value has none when its condition ends it instead, so it needs "
    "an " + INLINE_NOTE("else") + " block, which runs then, however many times the loop went round.",
    "Add an " + INLINE_HELP("else") + " block giving the loop's value when it ends without an " +
    INLINE_HELP("exit") + ".");
}

spp::analyse::errors::SppLoopUnusedValueError::SppLoopUnusedValueError(
  Ast const &loop, Ast const &exit_value) {
  AddHeader(142, "Loop Unused Value Error");
  AddCtxForErr(loop, "Nothing takes this loop's value");
  AddErr(exit_value, "Loop value given here");
  AddFooter(
    "The value after an " + INLINE_NOTE("exit") + " is the value of the loop, which is written here as a statement, "
    "so the value goes nowhere.",
    "Write " + INLINE_HELP("exit") + " with no value, or take the loop's value with a " +
    INLINE_HELP("let") + ".");
}

spp::analyse::errors::SppCfgUnknownKeyError::SppCfgUnknownKeyError(
  Ast const &arg, const StrView key) {
  AddHeader(118, "Cfg Unknown Key Error");
  AddErr(arg, key.empty() ? Str("Condition with no key here") : "Unknown key '" + Str(key) + "' here");
  AddFooter(
    "A " + INLINE_NOTE("!cfg") + " condition is a set of " + INLINE_NOTE("key=\"value\"") + " pairs, and an unknown "
    "key would make one that never holds.",
    "Use one of " + INLINE_HELP("mode") + ", " + INLINE_HELP("family") + ", " + INLINE_HELP("os") + ", " +
    INLINE_HELP("arch") + ", " + INLINE_HELP("env") + ", " + INLINE_HELP("pointer_width") + " or " +
    INLINE_HELP("endian") + ".");
}

spp::analyse::errors::SppCfgInvalidValueError::SppCfgInvalidValueError(
  Ast const &value, const StrView key, const StrView why) {
  AddHeader(119, "Cfg Invalid Value Error");
  AddErr(value, "Invalid value for '" + Str(key) + "' here");
  AddFooter(
    "The value " + Str(why) + ".",
    "Give a string naming one or more of the key's values, separated by " + INLINE_HELP("|") + ", optionally after a "
    "leading " + INLINE_HELP("!") + " to match all others, spelled as the target's folder name spells them.");
}

spp::analyse::errors::SppDiscardedValueError::SppDiscardedValueError(
  Ast const &expr, const StrView type_name) {
  AddHeader(95, "Discarded Value Error");
  AddErrExact(expr, "Expression of type " + INLINE_INFO(type_name) + " produces a value that must be used");
  AddFooter(
    "A value of a " + INLINE_NOTE("!must_use") + " type, or of a variant that may hold one, cannot be discarded: "
    "any other value nothing takes is dropped.",
    "Bind the value with " + INLINE_HELP("let") + ", return it with " + INLINE_HELP("ret") + ", or handle it.");
}

spp::analyse::errors::SppFeatureNotYetSupportedError::SppFeatureNotYetSupportedError(
  const NotYetSupportedFeature feature, Ast const &context, Ast const &site) {
  auto const &text = NotYetSupportedTexts().at(feature);
  AddHeader(100, "Feature Not Yet Supported Error");
  AddCtxForErr(context, Str(text.Ctx));
  AddErrExact(site, Str(text.Site));
  AddFooter(Str(text.Note), Str(text.Help));
}

spp::analyse::errors::SppGenOnceFinishesWithoutYieldingError::SppGenOnceFinishesWithoutYieldingError(
  Ast const &ret_stmt) {
  AddHeader(104, "GenOnce Finishes Without Yielding Error");
  AddErr(ret_stmt, "Finishes the coroutine here, on a path that has not yielded");
  AddFooter(
    "A 'GenOnce' is guaranteed to yield exactly once, which is what lets a caller read it as the value it yields\n\t"
    "rather than as a generator to be tested. A 'ret' reached before any 'gen' breaks that guarantee.",
    "Yield a value on this path before returning, or make the coroutine a 'Gen', which may yield nothing.");
}

spp::analyse::errors::SppFfiPackageNotOwnedError::SppFfiPackageNotOwnedError(
  Ast const &access_site, const StrView package, const StrView package_owner, const StrView accessing_owner) {
  AddHeader(120, "Ffi Package Not Owned Error");
  AddErr(access_site, "Use of the ffi package " + INLINE_INFO(package) + " here");
  AddFooter(
    "The ffi package '" + INLINE_NOTE(package) + "' is shipped by " + Str(package_owner) + ", not by " +
    Str(accessing_owner) + ", so only " + Str(package_owner) + " can name it.",
    "Ship the package in this project's own 'ffi' folder to use it directly, or go through " + Str(package_owner) +
    "'s own functions.");
}

spp::analyse::errors::SppDependencyNotDeclaredError::SppDependencyNotDeclaredError(
  Ast const &access_site, const StrView package, const StrView package_owner, const StrView accessing_owner) {
  AddHeader(121, "Dependency Not Declared Error");
  AddErr(access_site, "Use of the package " + INLINE_INFO(package) + " here");
  AddFooter(
    "The package '" + INLINE_NOTE(package) + "' is shipped by " + Str(package_owner) + ", which " +
    Str(accessing_owner) + " does not declare.",
    "Declare it under [vcs] in the 'spp.toml' of " + Str(accessing_owner) + " to use it directly.");
}

spp::analyse::errors::SppSpreadNotLastError::SppSpreadNotLastError(
  Ast const &spread, Ast const &after) {
  AddHeader(122, "Spread Not Last Error");
  AddCtxForErr(spread, "Spread into a variadic parameter here");
  AddErr(after, "Positional argument after the spread here");
  AddFooter(
    "A spread into a variadic parameter takes every positional argument from it on, so it must be the last one.",
    "Move the spread after the other positional arguments, or pass them by keyword.");
}

spp::analyse::errors::SppPackNotValueError::SppPackNotValueError(
  Ast const &use, Ast const &param) {
  AddHeader(123, "Pack Not A Value Error");
  AddCtxForErr(param, "Pack declared here");
  AddErr(use, "Pack used as a value here");
  AddFooter(
    "A pack is a list of values, not a value: it can be spread (" + INLINE_NOTE("..xs") + "), indexed (" +
    INLINE_NOTE("xs.0") + ") or collected into a tuple (" + INLINE_NOTE("(..xs)") + ").",
    "Spread it with " + INLINE_HELP("..xs") + ", or collect it into a tuple with " + INLINE_HELP("(..xs)") + ".");
}

spp::analyse::errors::SppSpreadInFoldError::SppSpreadInFoldError(
  Ast const &spread, Ast const &fold) {
  AddHeader(125, "Spread In Fold Error");
  AddCtxForErr(fold, "Fold here");
  AddErr(spread, "Spread in the folded call here");
  AddFooter(
    "A fold calls once per element of a tuple or pack it is given whole, where a spread would give every element to "
    "each call.",
    "Give the tuple or pack whole: " + INLINE_HELP("f(xs)..") + ", not " + INLINE_HELP("f(..xs)..") + ".");
}

spp::analyse::errors::SppFfiAttributeTypeError::SppFfiAttributeTypeError(
  Ast const &annotation, Ast const &attribute_type, const StrView what) {
  AddHeader(127, "Ffi Attribute Type Error");
  AddCtxForErr(annotation, "Class mirrors a c struct here");
  AddErr(attribute_type, "Attribute holds " + Str(what) + ", which c cannot");
  AddFooter(
    "An " + INLINE_NOTE("!ffi") + " class is laid out as c lays out its struct, field for field, so every attribute "
    "has to be something a c struct can hold: a number, a pointer, a fixed array of those, or another class laid out "
    "the c way.",
    "Mark the attribute's class " + INLINE_NOTE("!ffi") + " (or " + INLINE_NOTE("!conv(\"C\")") + "), or hold it "
    "behind a pointer.");
}

spp::analyse::errors::SppFfiSignatureTypeError::SppFfiSignatureTypeError(
  Ast const &function, Ast const &type, const StrView what) {
  AddHeader(143, "Ffi Signature Type Error");
  AddCtxForErr(function, "Ffi function here");
  AddErr(type, "Passed or returned by value, but is " + Str(what));
  AddFooter(
    "An " + INLINE_NOTE("!ffi") + " function is called as c calls it, so every value it takes or returns has to be one "
    "c has a type for: a number, a pointer, a tuple, or a class laid out the c way.",
    "Mark the class " + INLINE_NOTE("!ffi") + " (with " + INLINE_NOTE("transparent=true") + " if it stands for its one "
    "attribute), or pass a borrow of the value.");
}

spp::analyse::errors::SppFfiTransparentError::SppFfiTransparentError(
  Ast const &annotation, Ast const &marked, const StrView what) {
  AddHeader(144, "Ffi Transparent Error");
  AddCtxForErr(annotation, "Marked transparent here");
  AddErr(marked, "This is " + Str(what));
  AddFooter(
    "A transparent class stands for its one attribute in c, so it has to have exactly one, which c passes as a scalar: "
    "a number, a pointer, or another transparent class.",
    "Remove " + INLINE_NOTE("transparent") + ", so that c sees a struct.");
}

spp::analyse::errors::SppFoldWithoutSequenceError::SppFoldWithoutSequenceError(
  Ast const &args, Ast const &fold) {
  AddHeader(137, "Fold Without Sequence Error");
  AddCtxForErr(fold, "Fold here");
  AddErr(args, "No tuple or pack among these arguments");
  AddFooter(
    "A fold calls once per element of a tuple or pack it is given whole, so it needs one to count its calls by.",
    "Give the call a tuple or pack, " + INLINE_HELP("f(xs)..") + ", or call it once, without the " + INLINE_HELP("..") +
    ".");
}

spp::analyse::errors::SppNarrowedSubjectAssignedError::SppNarrowedSubjectAssignedError(
  Ast const &subject, Ast const &assigned) {
  AddHeader(138, "Narrowed Subject Assigned Error");
  AddCtxForErr(subject, "Subject declared here");
  AddErr(assigned, "Assigned whole where a case narrowed it");
  AddFooter(
    "In a branch that matched one member of its variant, the subject is read as that member, which writing all of it "
    "may change.",
    "Write a field through it, or assign the subject outside the " + INLINE_HELP("case") + ".");
}

spp::analyse::errors::SppFoldLengthMismatchError::SppFoldLengthMismatchError(
  Ast const &first, const std::size_t first_length, Ast const &other, const std::size_t other_length) {
  AddHeader(126, "Fold Length Mismatch Error");
  AddCtxForErr(first, "Folded here with " + std::to_string(first_length) + " element(s)");
  AddErr(other, "Folded here with " + std::to_string(other_length) + " element(s)");
  AddFooter(
    "A fold over packs calls once per element, taking one of each, so they must have as many elements.",
    "Fold packs of one length, or spread the longer one where its extra elements go.");
}

spp::analyse::errors::SppPackNotTypeError::SppPackNotTypeError(
  Ast const &use, Ast const &param) {
  AddHeader(124, "Pack Not A Type Error");
  AddCtxForErr(param, "Type pack declared here");
  AddErr(use, "Type pack used as a type here");
  AddFooter(
    "A type pack is a list of types, not a type: it can only be a generic argument (" + INLINE_NOTE("Tup[Ts]") + ").",
    "Use " + INLINE_HELP("Tup[Ts]") + " for the tuple of its types.");
}

SPP_MOD_END
