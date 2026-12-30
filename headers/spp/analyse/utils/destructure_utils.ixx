module;
#include <spp/macros.hpp>

export module spp.analyse.utils.destructure_utils;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::destructure_utils, struct ExpandedDestructure);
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

  /// What analysis makes of a destructure, which the later stages walk in
  /// this order.
  SPP_EXP_CLS struct ExpandedDestructure {
    /// The hidden temporary the value is bound to. Null when it is a place.
    Shared<VariableSymbol> Temp = nullptr;

    /// The "let" binding a view of the value, narrowed to the type an
    /// object pattern in a "case" names ("BodyFacts::Narrowed"). Null
    /// where nothing is narrowed.
    Shared<LetStatementInitializedAst> Narrowing = nullptr;

    /// The "let" per element that binds something.
    Vec<Shared<LetStatementInitializedAst>> Lets = {};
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

  /// The one ".." in "elems", or null; a second is an error.
  SPP_EXP_FUN auto SingleRest(
    LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems)
    -> LocalVariableDestructureSkipMultipleArgumentsAst const*;

  /// What a destructure's elements index: "val" when it names a place (or
  /// the "let" is uninitialized), else a hidden temporary bound to it, kept
  /// in "expanded".
  SPP_EXP_FUN auto MaterializeDestructureValue(
    ExpressionAst &val, Shared<TypeAst> const &val_type, ExpandedDestructure &expanded,
    ScopeManager &sm, CompilerMetaData const &meta) -> ExpressionAst const*;

  /// One element's "let" ("let <var> = <value>"), analysed and kept in
  /// "expanded".
  SPP_EXP_FUN auto AddElementLet(
    Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value, ExpandedDestructure &expanded,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// What an array or tuple destructure ("let [a, b] = x", "let (a, ..r) = t")
  /// supplies to "AnalyseDestructureSequence": the only parts the two kinds do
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

  /// Analysis of an array or tuple destructure: at most one "..", the value of
  /// the destructure's kind and size, then one "let" per element over its index
  /// of it (a bound ".." taking the elements it skips, a skip taking none).
  SPP_EXP_FUN auto AnalyseDestructureSequence(
    LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems,
    SequenceShape const &shape, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The memory check of a destructure: check the hidden temporary, the
  /// flow-typing "let" if there is one, and each expanded binding, then take
  /// apart the temporary if there is one, otherwise the source value.
  SPP_EXP_FUN auto CheckDestructureMemory(
    LocalVariableAst const &destructure, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Comp-time evaluation of a destructure: resolve the hidden temporary, the
  /// flow-typing "let" if there is one, and each expanded binding.
  SPP_EXP_FUN auto QueryDestructureCompTime(
    LocalVariableAst const &destructure, ScopeManager &sm, CompilerMetaData &meta) -> void;
}
