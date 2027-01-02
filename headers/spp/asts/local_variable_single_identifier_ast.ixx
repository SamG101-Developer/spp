module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_single_identifier_ast;
import spp.asts.ast_kind;
import spp.asts.local_variable_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableSingleIdentifierAst);
use(spp::asts, struct ConventionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct LocalVariableSingleIdentifierAliasAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct VariableSymbol);

/// A local variable defined by a single identifier, such as
/// "mut x", which defines a mutable local variable "x". It can
/// be nested inside other local variable asts, such as a tuple
/// destructure: "(mut x, y) = (1, 2)". As this ast is either a
/// parameter or part of a "let" statement, it will introduce a
/// symbol into the local scope.
SPP_EXP_CLS struct spp::asts::LocalVariableSingleIdentifierAst final : LocalVariableAst {
  SPP_AST_KEY_FUNCTIONS(LocalVariableSingleIdentifierAst);

  /// A convention can ONLY be attached via the "case"
  /// expression pattern matching system. This allows borrows
  /// to be introduced into an inner scope (the case branch
  /// scope), and is needed here as well as in
  /// "CasePatternVariantSingleIdentifierAst", for mutability
  /// checking reasons.
  Unique<ConventionAst> Conv;

  /// The optional "mut" token, nullptr if not provided. Marks
  /// the variable as modifiable after its initial assignment.
  lex::Token TokMut;

  /// The name used to refer to the variable in the local
  /// scope. It will be saved against the symbol in the current
  /// scope's symbol table.
  Shared<IdentifierAst> Name;

  /// The optional alias, to refer to the variable by a
  /// different name. This is useful in destructuring, to
  /// prevent conflicting variables when types have the same
  /// attribute names: "case my_value is Some(val as alias)".
  Unique<LocalVariableSingleIdentifierAliasAst> Alias;

  LocalVariableSingleIdentifierAst(
    lex::Token tok_mut,
    decltype(Name) name,
    decltype(Alias) &&alias);

  ~LocalVariableSingleIdentifierAst() override;

  SPP_ATTR_NODISCARD auto BindsByMove() const -> bool override;

  auto Analyse(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(
    ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx, LocalInit const &init) -> void override;

  auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  SPP_ATTR_NODISCARD auto BoundNames() const -> Vec<IdentifierAst const*> override;

  SPP_ATTR_NODISCARD auto ExtractName() const -> Shared<IdentifierAst> override;

  /// The name this declares: the alias when there is one.
  SPP_ATTR_NODISCARD auto BoundName() const -> Shared<IdentifierAst> const&;

  /// From here on, this binding declares "flow", a flow-typed copy
  /// of its symbol (a destructure narrowing what it indexes): what
  /// a later walk finds under the name, where the "let" is written.
  auto Narrow(Shared<VariableSymbol> const &flow, Scope &scope) -> void;

  /// The scope this binding is declared in, when not the one it is
  /// written in: a lowering's hidden temporary made inside an "and"'s
  /// right operand lives in the condition around it
  /// ("Scope::TemporaryHome", "expr_utils::HoistOnce").
  Scope *DeclareIn = nullptr;

private:
  /// The scope this binding is declared in ("DeclareIn", else the
  /// current one).
  SPP_ATTR_NODISCARD auto _Home(
    ScopeManager const &sm) const -> Scope*;

  /// The symbol this binding's analysis created. This helps
  /// avoid issues with shadowing / redeclaring; the true
  /// symbol is stamped onto this AST.
  Shared<VariableSymbol> _Symbol;

  /// This binding's symbol, without declaring it. Either read
  /// from the stamp, otherwise pull from the symbol table.
  SPP_ATTR_NODISCARD auto _Own(
    ScopeManager const &sm) const -> VariableSymbol*;

  /// The symbol this binding declares, before it is declared: its
  /// own, or for a clone walked over its original's scope (which
  /// has none), the one its original recorded there.
  SPP_ATTR_NODISCARD auto _Binding(
    ScopeManager const &sm) const -> VariableSymbol*;

  /// Declare this binding in the current scope, (add the var
  /// symbol into the scope). Future asts will see this symbol.
  auto _Declare(
    ScopeManager &sm) const -> VariableSymbol*;
};
