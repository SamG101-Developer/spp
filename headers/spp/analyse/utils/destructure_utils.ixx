module;
#include <spp/macros.hpp>

export module spp.analyse.utils.destructure_utils;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::destructure_utils, struct NarrowedSubject);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct LocalVariableAst);
use(spp::asts, struct LocalVariableDestructureSkipMultipleArgumentsAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::analyse::utils::destructure_utils {
  constexpr auto kUnmatchableTag = "_UNMATCHABLE";

  /// The value an object pattern matches, and it seen as the type the
  /// pattern names: over the same storage until code generation points
  /// it at the variant's member ("NarrowFlowSymbol"). Both null where
  /// nothing is narrowed.
  SPP_EXP_CLS struct NarrowedSubject {
    Shared<VariableSymbol> Subject, Narrowed;
  };

  /// "subject" narrowed to "type", which was written as "written": a
  /// borrow when that is one. The caller says what it is a view of.
  SPP_EXP_FUN auto NarrowSubject(
    Shared<VariableSymbol> subject, Shared<TypeAst> type,
    TypeAst const &written) -> NarrowedSubject;

  /// Extract the names of the bindings at any depth, using a transform mapping
  /// to the "ExtractNames" function.
  SPP_EXP_FUN auto GetNestedBindingIdentifiers(
    Vec<Unique<LocalVariableAst>> const &elems) -> Vec<Shared<IdentifierAst>>;

  /// Create an unmatchable identifier at the given position. This just wraps
  /// the "kUnmatchableTag" into a shared pointer.
  SPP_EXP_FUN auto UnmatchableSingleIdentifier(
    std::size_t pos) -> Shared<IdentifierAst>;

  /// When the value being destructured doesn't name any storage, then
  /// materialize it and take parts of the materialization, otherwise we end up
  /// cloning the temporary and breaking lots of analysis.
  SPP_EXP_FUN auto BindDestructureTemporary(
    ExpressionAst &val, Shared<TypeAst> const &val_type,
    ScopeManager &sm) -> Shared<IdentifierAst>;

  /// The one ".." in "elems", or null; a second is an error.
  SPP_EXP_FUN auto SingleRest(
    LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems)
    -> LocalVariableDestructureSkipMultipleArgumentsAst const*;

  /// What a destructure's elements index: "val" when it names a place (or
  /// the "let" is uninitialized), else a hidden temporary bound to it
  /// ("tmp_name", cleared otherwise, as a clone may carry one).
  SPP_EXP_FUN auto MaterializeDestructureValue(
    ExpressionAst &val, Shared<TypeAst> const &val_type, Shared<IdentifierAst> &tmp_name,
    ScopeManager &sm, CompilerMetaData const &meta) -> ExpressionAst const*;

  /// One element's "let" ("let <var> = <value>"), marked as from a case
  /// pattern if the destructure is, analysed and kept in "new_asts".
  SPP_EXP_FUN auto AddElementLet(
    Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value, bool from_case_pattern,
    Vec<Unique<LetStatementInitializedAst>> &new_asts, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// What an array or tuple destructure ("let [a, b] = x", "let (a, ..r) = t")
  /// supplies to "DestructureSequenceStage7": the only parts the two kinds do
  /// differently.
  SPP_EXP_CLS struct SequenceShape {
    /// Check the value is of the kind (raising the kind's own error), and
    /// answer its element count.
    Func<std::size_t(ExpressionAst const &val, Shared<TypeAst> const &val_type)> CheckAndCount;

    /// Raise the kind's size-mismatch error: "lhs" elements written against a
    /// value of "rhs".
    Func<void(std::size_t lhs, ExpressionAst const &val, std::size_t rhs)> RaiseSizeMismatch;

    /// The literal a bound ".." collects its elements into.
    Func<Unique<ExpressionAst>(Vec<Unique<ExpressionAst>> &&elems)> MakeRest;
  };

  /// Stage 7 of an array or tuple destructure: at most one "..", the value of
  /// the destructure's kind and size, bound to a hidden temporary unless it
  /// names a place ("tmp_name"), then one "let" per element over its index of
  /// it (a bound ".." taking the elements it skips, a skip taking none),
  /// analysed and kept in "new_asts".
  SPP_EXP_FUN auto DestructureSequenceStage7(
    LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems,
    SequenceShape const &shape, Shared<IdentifierAst> &tmp_name,
    Vec<Unique<LetStatementInitializedAst>> &new_asts, bool from_case_pattern,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Stage 8 for a destructure: check the hidden temporary, the flow-typing
  /// "let" if there is one, and each expanded binding, then take apart the
  /// temporary if there is one, otherwise the source value.
  SPP_EXP_FUN auto DestructureStage8(
    LocalVariableAst const &destructure,
    Vec<Unique<LetStatementInitializedAst>> const &new_asts,
    Shared<IdentifierAst> const &tmp_name, Opt<LetStatementInitializedAst&> cond_let,
    bool from_case_pattern, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Put the hidden temporary back under its name in the
  /// current scope. Like a "let" binding, every walk after
  /// stage 7 enters the scope with it hidden, so it holds
  /// nothing until the destructure is reached. Its binding was
  /// recorded at stage 7, so a later stage without it is an ICE.
  SPP_EXP_FUN auto DeclareDestructureTemp(
    IdentifierAst const &tmp_name, ScopeManager const &sm) -> VariableSymbol&;

  /// Comp-time evaluation of a destructure: resolve the hidden temporary, the
  /// flow-typing "let" if there is one, and each expanded binding.
  SPP_EXP_FUN auto DestructureEvaluateCompTime(
    Vec<Unique<LetStatementInitializedAst>> const &new_asts,
    Shared<IdentifierAst> const &tmp_name, Opt<LetStatementInitializedAst&> cond_let,
    ScopeManager &sm, CompilerMetaData &meta) -> void;
}
