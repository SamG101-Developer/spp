module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.destructure_utils;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.local_variable_destructure_skip_single_argument_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_sym_info;
import spp.utils.ice;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::analyse::utils::destructure_utils, ExpandedDestructure);
use_alias(spp::analyse::utils::destructure_utils, NarrowedSubject);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, LetStatementInitializedAst);
use_alias(spp::asts, LocalVariableAst);
use_alias(spp::asts, LocalVariableDestructureSkipMultipleArgumentsAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);

namespace spp::analyse::utils::destructure_utils {
  /// The value a destructure names ("let Self(fd) = self") taken
  /// apart ("mem_utils::TakeApart"): its type's own "drop" never runs
  /// (how a type's method disarms it), binding every owned part moves
  /// it whole, and what the bindings skipped its owner drops field by
  /// field.
  static auto ConsumeDestructureSource(
    Ast const &owner, bool from_case_pattern,
    ScopeManager &sm, CompilerMetaData const &meta) -> void;

  /// Check the value moved into a destructure's hidden temporary
  /// "temp", then declare "temp" holding it.
  static auto DestructureTempStage8(
    Ast const &owner, Shared<VariableSymbol> const &temp,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A hidden temporary for "val", which names no storage: its parts
  /// are taken from the temporary, as copies of the value would each
  /// be analysed. Recorded as a "let" binding, so each later walk
  /// hides it until the destructure declares it again.
  static auto BindDestructureTemporary(
    ExpressionAst &val, Shared<TypeAst> const &val_type,
    ScopeManager const &sm) -> Shared<VariableSymbol>;
}

auto spp::analyse::utils::destructure_utils::ConsumeDestructureSource(
  Ast const &owner, const bool from_case_pattern,
  ScopeManager &sm, CompilerMetaData const &meta) -> void {
  // A case pattern only answers for the parts of a subject its
  // "case" can take ("meta.CaseSubject"); the "case" itself takes
  // the subject, on the branch's match edge.
  if (from_case_pattern and meta.CaseSubject == nullptr) { return; }

  // If this is for a let statement + local variable destructure
  // (not a case pattern), then there must be a value, and it
  // must name existing storage.
  const auto val = meta.LetStatementValue;
  if (val == nullptr or not expr_utils::IsPlace(*val, *sm.CurrentScope)) { return; }

  // Get the outermost (root) symbol for the value being
  // destructured: through a view, its owner ("regions::PlaceOf").
  const auto sym = sm.CurrentScope->FindVarSymbolOutermost(*val).first;
  if (sym == nullptr) { Ice(*val, *sm.CurrentScope, "destructured place has no root variable symbol"); }
  const auto place = regions::PlaceOf(*val, *sm.CurrentScope, meta);
  auto const *const holder = place->Root;

  // Destructuring a borrow reads through it. The value behind
  // it belongs to someone else, so it is not consumed here.
  if (sym->IsBorrow() or holder->IsBorrow()) { return; }

  // The value has to still be there to be taken apart. Each
  // bound part is checked as it is read, but a destructure
  // binding nothing ("let L() = l") reads no part, so a value
  // already moved away was consumed a second time unnoticed.
  if (val->To<IdentifierAst>() != nullptr) { mem_utils::RaiseIfMoved(*holder, *val, *sm.CurrentScope); }

  // The "case" subject itself is taken on the branch's
  // match edge; a part nested inside it is taken here. The
  // pattern's "let" holds a copy of the condition, so the
  // two are compared by the place they name.
  if (from_case_pattern and meta.CaseCondition != nullptr
    and place == regions::PlaceOf(*meta.CaseCondition, *sm.CurrentScope, meta)) {
    return;
  }
  mem_utils::TakeApart(*sym, *val, owner, true, sm, meta);
}

auto spp::analyse::utils::destructure_utils::DestructureTempStage8(
  Ast const &owner, Shared<VariableSymbol> const &temp,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using mem_utils::ValidateSymbolMemory;
  // The value is moved into the temporary as a whole, so it
  // is checked (and consumed) once here, rather than once
  // per expanded "let". This traversal is also what walks
  // the scopes the value created in stage 7. What the value
  // lends ("v[0]", a borrow into "v") is held by the temporary,
  // as by a "let" binding ("AssignmentTargetSymbol").
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.AssignmentTarget = temp->Name;
    meta.AssignmentTargetSymbol = temp.get();
    meta.LetStatementValue->Stage8_CheckMemory(sm, meta);
  }
  ValidateSymbolMemory(
    *meta.LetStatementValue, owner, sm, meta);

  // Declare the temporary only now the value is checked, so
  // a "ret" before this statement, or out of a "?" in the
  // value, finds nothing held. Then mark it initialized, and
  // holding what the value lent it.
  sm.CurrentScope->DeclareLetBinding(temp);
  memory_state::StateOf(*sm.CurrentScope, *temp).InitializedBy(*temp->Name);
  memory_state::ActivateLoans(memory_state::LoansOf(*sm.CurrentScope), *temp);
}

auto spp::analyse::utils::destructure_utils::GetNestedBindingIdentifiers(
  Vec<Unique<LocalVariableAst>> const &elems) -> Vec<Shared<IdentifierAst>> {
  // Recursively walk the destructure pattern to extract all
  // identifiers.
  return elems
    | genex::views::transform(&LocalVariableAst::ExtractNames)
    | genex::views::join
    | genex::to<Vec>();
}

auto spp::analyse::utils::destructure_utils::UnmatchableSingleIdentifier(
  const std::size_t pos) -> Shared<IdentifierAst> {
  // No single identifier represents a binding destructuring.
  return MakeShared<IdentifierAst>(pos, kUnmatchableTag);
}

auto spp::analyse::utils::destructure_utils::NarrowSubject(
  Shared<VariableSymbol> subject, Shared<TypeAst> type,
  TypeAst const &written) -> NarrowedSubject {
  // A copy of the symbol, sharing its storage.
  auto narrowed = MakeShared<VariableSymbol>(*subject);
  narrowed->LlvmInfo = subject->LlvmInfo;
  narrowed->Type = std::move(type);
  if (written.GetConvention() != nullptr) { narrowed->MemInfo->AstBorrowed = &written; }
  return {.Subject = std::move(subject), .Narrowed = std::move(narrowed)};
}

auto spp::analyse::utils::destructure_utils::BindDestructureTemporary(
  ExpressionAst &val, Shared<TypeAst> const &val_type,
  ScopeManager const &sm) -> Shared<VariableSymbol> {
  // The lexer has no "$" token, so no written name starts with
  // one, and the temporary can never collide with a real binding.
  const auto name = MakeShared<IdentifierAst>(val.PosEnd(), "$_dst_" + spp::utils::Uid());

  // Mirror the symbol an initialized single-identifier "let"
  // would create.
  const auto sym = MakeShared<VariableSymbol>(
    name, val_type, sm.CurrentScope, VariableKind::Temporary, true);
  memory_state::StateOf(*sm.CurrentScope, *sym).AstInitialization = name.get();
  memory_state::StateOf(*sm.CurrentScope, *sym).AstLastInitialization = name.get();

  // Carry the value's convention over, so that destructuring
  // a borrow yields borrowed elements.
  if (val_type->GetConvention() != nullptr) {
    sym->MemInfo->AstBorrowed = &val;
  }

  sm.CurrentScope->RecordLetBinding(sym);
  sm.CurrentScope->DeclareLetBinding(sym);
  return sym;
}

auto spp::analyse::utils::destructure_utils::DestructureEvaluateCompTime(
  LocalVariableAst const &destructure, ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The owning "let" has already resolved the value, so the
  // hidden temporary takes a copy of that result rather than
  // resolving the value (and walking its scopes) again. Then the
  // flow-typing variable, if there is one, and each element.
  auto const &expanded = meta.Facts->Destructures.Of(destructure);
  if (expanded.Temp != nullptr) {
    sm.CurrentScope->DeclareLetBinding(expanded.Temp);
    expanded.Temp->CompTimeValue = AstClone(meta.CompTimeResult);
  }
  if (expanded.Narrowing != nullptr) { expanded.Narrowing->EvaluateCompTime(sm, meta); }
  for (auto const &let : expanded.Lets) { let->EvaluateCompTime(sm, meta); }
}

auto spp::analyse::utils::destructure_utils::DestructureStage8(
  LocalVariableAst const &destructure, ScopeManager &sm, CompilerMetaData &meta) -> void {
  auto const &[temp, narrowing, lets] = meta.Facts->Destructures.Of(destructure);
  const auto from_case_pattern = destructure.IsFromCasePattern();

  // The hidden temporary holds the only analysis of the value,
  // so the value is checked (and its scopes walked) here, then
  // the flow-typing variable, if flow typing introduced one.
  if (temp != nullptr) { DestructureTempStage8(destructure, temp, sm, meta); }
  if (narrowing != nullptr) { narrowing->Stage8_CheckMemory(sm, meta); }

  // Check the memory state of the elements. Each expanded
  // binding reads one field off the value, so each records
  // a partial move of it, and the destructure marks the
  // whole value moved once they are done.
  for (auto const &let : lets) { let->Stage8_CheckMemory(sm, meta); }

  // A value made on the spot ("let P(a, ..) = mk()") is held by
  // the hidden temporary, taken apart as a named value is: what the
  // bindings skipped stays with it, and it drops that where its
  // scope ends. A case pattern binding nothing by move is a test of
  // the shape, and takes nothing; a "let" always takes its value.
  if (temp != nullptr) {
    // A case pattern that moves nothing out only tests the shape of a value the "case" keeps (and drops): the
    // temporary is a view of it, owning nothing.
    if (from_case_pattern and not destructure.BindsByMove()) {
      memory_state::StateOf(*sm.CurrentScope, *temp).MovedBy(*temp->Name);
      return;
    }
    mem_utils::TakeApart(*temp, *temp->Name, *temp->Name, true, sm, meta);
    return;
  }
  if (from_case_pattern and not destructure.BindsByMove()) { return; }
  ConsumeDestructureSource(destructure, from_case_pattern, sm, meta);
}

auto spp::analyse::utils::destructure_utils::SingleRest(
  LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems)
  -> LocalVariableDestructureSkipMultipleArgumentsAst const* {
  const auto rests = elems
    | genex::views::ptr
    | genex::views::cast_dynamic<LocalVariableDestructureSkipMultipleArgumentsAst*>
    | genex::to<Vec>();
  RaiseIf<errors::SppMultipleRestPatternsError>(rests.size() > 1, ERR_ARGS(self, *rests[0], *rests[1]));
  return rests.empty() ? nullptr : rests[0];
}

auto spp::analyse::utils::destructure_utils::MaterializeDestructureValue(
  ExpressionAst &val, Shared<TypeAst> const &val_type, ExpandedDestructure &expanded,
  ScopeManager &sm, CompilerMetaData const &meta) -> ExpressionAst const* {
  if (expr_utils::IsPlace(val, *sm.CurrentScope) or meta.LetStatementFromUninitialized) {
    return &val;
  }
  expanded.Temp = BindDestructureTemporary(val, val_type, sm);
  return expanded.Temp->Name.get();
}

auto spp::analyse::utils::destructure_utils::AddElementLet(
  Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value, ExpandedDestructure &expanded,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  auto let = asts::MakeLet(std::move(var), std::move(value));
  let->Stage7_AnalyseSemantics(sm, meta);
  expanded.Lets.emplace_back(std::move(let));
}

auto spp::analyse::utils::destructure_utils::DestructureSequenceStage7(
  LocalVariableAst const &self, Vec<Unique<LocalVariableAst>> const &elems,
  SequenceShape const &shape, ScopeManager &sm, CompilerMetaData &meta) -> void {
  using asts::LocalVariableDestructureSkipSingleArgumentAst;

  // Only 1 "multi-skip" allowed in a destructure.
  const auto rest = SingleRest(self, elems);

  // The value is of the destructure's kind, with as many elements as are written (fewer only with a "..").
  const auto val = meta.LetStatementValue;
  const auto val_type = val->InferType(sm, meta);
  const auto num_lhs_elems = elems.size();
  const auto num_rhs_elems = shape.CheckAndCount(*val, val_type);
  if ((num_lhs_elems < num_rhs_elems and rest == nullptr) or num_lhs_elems > num_rhs_elems) {
    shape.RaiseSizeMismatch(num_lhs_elems, *val, num_rhs_elems);
  }

  // Bind the value to a hidden temporary, and index that from every element, so the value is analysed and evaluated
  // once for the whole pattern.
  auto &expanded = meta.Facts->Destructures.Set(self, {});
  const auto effective_val = MaterializeDestructureValue(*val, val_type, expanded, sm, meta);
  const auto index_of = [&](const std::size_t i) -> Unique<ExpressionAst> {
    return expr_utils::ElementAccess(*effective_val, i);
  };

  // Elements before the skip keep their own position; elements after it are counted back from the end of the value
  // (there are "num_lhs_elems - skip_index - 1" of them), not forward from "num_lhs_elems", which would over-count by
  // the (unindexed) skip slot itself.
  const auto skip_index = rest != nullptr
    ? genex::position(elems | genex::views::ptr, [&](auto const &x) { return x == rest; }).value()
    : elems.size() - 1;

  // A bound ".." ("let [a, ..b, c] = t") collects what it skips.
  auto bound_multi_skip = Unique<ExpressionAst>(nullptr);
  if (rest != nullptr and rest->Binding != nullptr) {
    auto skipped = Vec<Unique<ExpressionAst>>();
    for (auto i = skip_index; i < skip_index + num_rhs_elems - num_lhs_elems + 1; ++i) {
      skipped.emplace_back(index_of(i));
    }
    bound_multi_skip = shape.MakeRest(std::move(skipped));
  }

  auto indexes = genex::views::iota(0uz, skip_index + 1uz) | genex::to<Vec>();
  indexes.append_range(
    genex::views::iota(num_rhs_elems - num_lhs_elems + skip_index + 1uz, num_rhs_elems) | genex::to<Vec>());

  // One "let" per element; a skip ("_", or an unbound "..") converts to nothing.
  const auto add_let = [&](Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value) {
    AddElementLet(std::move(var), std::move(value), expanded, sm, meta);
  };
  for (auto const &[i, elem] : genex::views::zip(indexes, elems | genex::views::ptr)) {
    if (elem == rest) {
      if (rest->Binding != nullptr) { add_let(AstClone(rest->Binding), std::move(bound_multi_skip)); }
    }
    else if (elem->To<LocalVariableDestructureSkipSingleArgumentAst>() == nullptr) {
      add_let(AstClone(elem), index_of(i));
    }
  }
}
