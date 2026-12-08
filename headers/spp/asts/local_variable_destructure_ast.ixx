module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_destructure_ast;
import spp.asts.local_variable_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableDestructureAst);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct TokenAst);

/// Base class for the destructuring "let" patterns (tuple, array,
/// object). Each is lowered at stage 7 into one "let" per element
/// over the value, bound once to a hidden temporary unless it is
/// a place; every later stage walks those "let"s.
SPP_EXP_CLS struct spp::asts::LocalVariableDestructureAst : LocalVariableAst {
  /// The token opening the pattern: "(" or "[".
  Unique<TokenAst> TokL;

  /// The patterns destructured from the value. Each element can be
  /// a single identifier, a nested destructure, a skip, or a literal.
  Vec<Unique<LocalVariableAst>> Elems;

  /// The token closing the pattern: ")" or "]".
  Unique<TokenAst> TokR;

  LocalVariableDestructureAst(
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elems,
    decltype(TokR) &&tok_r);

  ~LocalVariableDestructureAst() override;

  /// A destructure binds if any of its elements does. An empty one,
  /// or one made only of skips, is a shape test and takes nothing.
  SPP_ATTR_NODISCARD auto BindsByMove() const -> bool override;

  auto Stage8_CheckMemory(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(
    ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx, LocalInit const &init) -> void override;

  auto EvaluateCompTime(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  SPP_ATTR_NODISCARD auto ExtractNames() const -> Vec<Shared<IdentifierAst>> override;

  SPP_ATTR_NODISCARD auto ExtractName() const -> Shared<IdentifierAst> override;

protected:
  /// The "let" per element, made at stage 7.
  Vec<Unique<LetStatementInitializedAst>> _NewAsts;

  /// The hidden temporary the value is bound to, unless it is a place.
  Shared<IdentifierAst> _TmpName;

  /// An object pattern from a "case" narrowing the value to the type
  /// it names: the "let" binding the narrowed view, the view as it
  /// was declared, and the narrowed symbol replacing it. Null
  /// otherwise.
  Unique<LetStatementInitializedAst> _CondLet;
  Shared<VariableSymbol> _CondSymbol;
  Shared<VariableSymbol> _FlowSymbol;

  /// Copy what stage 7 made, and the case-pattern mark, onto a clone.
  auto _CloneInto(LocalVariableDestructureAst &clone) const -> void;

  /// Text of the pattern: its tokens around its elements.
  SPP_ATTR_NODISCARD auto _PatternString() const -> Str;
};
