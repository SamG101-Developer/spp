module;
#include <spp/macros.hpp>

export module spp.asts.annotation_ast;
import spp.analyse.utils.annotation_utils;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(AnnotationAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct ClassPrototypeAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::codegen, class Abi);

/// An annotation is used to represent a behavioural transformation inside an
/// ast, such as marking a method as virtual or a type as private, etc.
SPP_EXP_CLS struct spp::asts::AnnotationAst final : Ast {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS_NEVER_PRINTED(AnnotationAst);

  /// The ! token starting this annotation ast.
  lex::Token TokExclamationMark;

  /// The name of the annotation (could be postfix static).
  Unique<ExpressionAst> Name;

  /// The generic arguments into the annotation: !extend[Copy](). These will
  /// likely be nullptr for the builtin asts. Currently not used by any.
  Unique<GenericArgumentGroupAst> GnArgGroup;

  /// The function arguments into annotation: !ffi(symbol="CRYPTO_memcmp"), as
  /// written. Read one by its parameter with "Arg".
  Unique<FunctionCallArgumentGroupAst> FnArgGroup;

  /// Which builtin annotation this is ("kNone" for a custom one), resolved from
  /// the function it names once every name is declared ("ApplyBuiltin"); a
  /// "!cfg" or "!extends" sooner, by how it is written ("cfg::ApplyCfg").
  analyse::utils::annotation_utils::BuiltinAnnotation Builtin{};

  AnnotationAst(
    lex::Token tok_exclamation_mark,
    decltype(Name) &&name,
    decltype(GnArgGroup) &&gn_arg_group,
    decltype(FnArgGroup) &&fn_arg_group);

  ~AnnotationAst() override;

  /// Apply every annotation in a module's (or a class's, or "sup" block's) body
  /// ("ApplyBuiltin"), looked for from the module's scope. Run once every
  /// module's names are declared, and before anything reads a declaration. A
  /// function's overloads are checked to share a visibility on the way.
  static auto ApplyAllIn(Ast &body, Scope const &scope) -> void;

  /// Find which builtin this is ("Builtin"), and set what it stands for on the
  /// ast it is on: a visibility, a function's fields (virtual, abstract, ..), a
  /// class's markers. Whether it can be on that ast is checked in analysis, but
  /// for "!annotation", which is checked to be on a "cmp" function here.
  auto ApplyBuiltin(Scope const &scope) -> void;

  /// Analyse the generic arguments and function arguments (if provided), and do
  /// overload resolution on the target, checking it exists (particularly for
  /// custom annotations), and that the target ast is a valid target.
  auto Analyse(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The argument for the parameter "name", written by keyword or, as the
  /// parameter at "position", without one. Null if there is none.
  SPP_ATTR_NODISCARD auto Arg(const char *name, std::size_t position) const -> FunctionCallArgumentAst const*;

  /// The convention name a "!conv" is written with, empty if it is not a string
  /// literal. Needed for class and function prototype analysis.
  SPP_ATTR_NODISCARD auto ConvName() const -> Str;

private:
  /// The function that defines this ("std::annotations::public" is found in
  /// "std" -> "annotations"), or null. Looked for from the module: a member may
  /// have the annotation's name ("!public public: U32").
  SPP_ATTR_NODISCARD auto _DefinitionIn(Scope const &scope) const -> VariableSymbol const*;

  /// The name to call it by in "scope": as written, or the full path of
  /// "_DefinitionIn" where a member hides it.
  SPP_ATTR_NODISCARD auto _DefinitionName(Scope const &scope) const -> Unique<ExpressionAst>;

  /// The arguments as they are passed to the target
  /// ("PostfixExpressionOperatorFunctionCallAst::Passed"), null until analysis.
  Unique<FunctionCallArgumentGroupAst> _Passed;

  /// Evaluate the annotation definition's "target" bitmask and check the ast
  /// this is applied to is one of its kinds. Safe to do it like this, because
  /// properties for builtins silently fail (fine) for non-matched asts.
  auto _CheckTarget(
    analyse::utils::annotation_utils::AnnotationInfo &annotation_info, ScopeManager const &sm,
    CompilerMetaData &meta) -> void;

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
