module;
#include <spp/macros.hpp>

export module spp.asts.annotation_ast;
import spp.analyse.utils.annotation_utils;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.utils.types;
import std;

use_common(AnnotationAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct ClassPrototypeAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct TokenAst);
use(spp::codegen, class Abi);

/// An annotation is used to represent a behavioural transformation inside an
/// ast, such as marking a method as virtual or a type as private, etc.
SPP_EXP_CLS struct spp::asts::AnnotationAst final : Ast {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(AnnotationAst);

  /// The ! token starting this annotation ast.
  Unique<TokenAst> TokExclamationMark;

  /// The name of the annotation (could be postfix static).
  Unique<ExpressionAst> Name;

  /// The generic arguments into the annotation: !extend[Copy](). These will
  /// likely be nullptr for the builtin asts. Currently not used by any.
  Unique<GenericArgumentGroupAst> GnArgGroup;

  /// The function arguments into annotation: !ffi(symbol="CRYPTO_memcmp"), as
  /// written. Read one by its parameter with "Arg".
  Unique<FunctionCallArgumentGroupAst> FnArgGroup;

  /// Which builtin annotation this is ("kNone" for a custom one), resolved from
  /// the function it names after stage 2 ("NameBuiltin").
  analyse::utils::annotation_utils::BuiltinAnnotation Builtin{};

  AnnotationAst(
    decltype(TokExclamationMark) &&tok_exclamation_mark,
    decltype(Name) &&name,
    decltype(GnArgGroup) &&gn_arg_group,
    decltype(FnArgGroup) &&fn_arg_group);

  ~AnnotationAst() override;

  /// Name every annotation in a module's (or a class's, or "sup" block's) body
  /// ("NameBuiltin"), looked for from the module's scope. Run once stage 2 has
  /// declared every module's names, and before anything reads a visibility.
  static auto NameAllIn(Ast &body, Scope const &scope) -> void;

  /// Find which builtin this is ("Builtin"), and give what it is on the
  /// visibility it stands for. A "!annotation" is checked to be on a "cmp"
  /// function, as stage 5 relies on it.
  auto NameBuiltin(Scope const &scope) -> void;

  /// For builtin annotations, set fields on context asts based on the
  /// annotations, like virtual/abstract, the visibility etc, which are all
  /// checked in stage6+, maintaining the order agnostic behaviour.
  auto Stage5_LoadSupScopes(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Analyse the generic arguments and function arguments (if provided), and do
  /// overload resolution on the target, checking it exists (particularly for
  /// custom annotations), and that the target ast is a valid target.
  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The argument for the parameter "name", null if there is none. Until this
  /// is analysed, only one written by keyword is found.
  SPP_ATTR_NODISCARD auto Arg(const char *name) const -> FunctionCallArgumentAst const*;

  /// The convention name a "!conv" is written with, empty if it is not a string
  /// literal. Needed for class and function prototype analysis.
  SPP_ATTR_NODISCARD auto ConvName() const -> Str;

private:
  /// The target that this annotation is ie the function prototype defining it.
  /// For example, if "!public" is used, then the target is the "fun public()"
  /// function in annotations.spp.
  FunctionPrototypeAst *_Target;

  /// The arguments as they are passed to the target
  /// ("PostfixExpressionOperatorFunctionCallAst::Passed"), null until stage 7.
  Unique<FunctionCallArgumentGroupAst> _Passed;

  /// Evaluate the annotation definition's "target" bitmask and check the ast
  /// this is applied to is one of its kinds. Safe to do it like this, because
  /// properties for builtins silently fail (fine) for non-matched asts.
  auto _CheckTarget(ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Mark the function this builtin annotation is applied to.
  auto _MarkFun(FunctionPrototypeAst &fun) -> void;

  /// Mark the class this builtin annotation is applied to, and its symbol.
  auto _MarkCls(ClassPrototypeAst &cls, TypeSymbol &cls_sym) -> void;

  /// Whether an "!ffi" is written with "transparent=true".
  SPP_ATTR_NODISCARD auto _IsTransparent() const -> bool;

  /// The convention a "!conv" names, raising an unknown identifier for a name
  /// no convention has. Null if it names none at all.
  SPP_ATTR_NODISCARD auto _NamedAbi() const -> Abi const*;

  /// The argument a "!conv" names its convention with, or null. This gets
  /// stringified for the "ConvName()" method.
  SPP_ATTR_NODISCARD auto _ConvNameArg() const -> ExpressionAst const*;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::AnnotationAst)
