module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.mem_utils;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.borrows;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.identifier_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.spread_expression_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, SpreadExpressionAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::mem_utils {
  /// Whether "sym" holds a loan of its own, not one a generator's yield
  /// gave it (which stays with the generator's frame).
  static auto HoldsOwnLoans(
    memory_state::LoanSet const &loans, VariableSymbol const &sym) -> bool;

  /// The elements of a tuple or array literal ("[x; n]" has the one), or
  /// nothing for any other value.
  static auto LiteralElements(
    ExpressionAst &value) -> Opt<Vec<ExpressionAst*>>;

  /// Raise if using "sym" here breaks a loan: one of it (held by
  /// a coroutine, a future, a closure, or the binding a yielded
  /// or indexed borrow went to), or one it holds itself. "named" is
  /// what the use names: "sym" itself, or a view of it, whose being
  /// a borrow is what says one is passed on.
  static auto RaiseIfBadEscapingBorrow(
    VariableSymbol const &sym, VariableSymbol const &named, Ast const &value_ast, Ast const &move_ast,
    bool moves_value, SymbolMemoryOptions const &options, ScopeManager const &sm,
    CompilerMetaData const &meta) -> void;


  /// Raise if "sym" was initialized, moved, partially moved,
  /// or holding an escaping borrow on only some of the paths
  /// reaching "usage" (the branches of a "case", the ways
  /// out of a loop). A part maybe moved only matters to a use
  /// that reaches it: "p.b" is whole on every path even where
  /// "p.a" was taken on one of them.
  static auto RaiseIfInconsistent(
    VariableSymbol const &sym, Ast const &usage, SymbolMemoryOptions const &options, Scope const &scope,
    CompilerMetaData const &meta) -> void;
}

/// [CHECKED]
auto spp::analyse::utils::mem_utils::RaiseIfBadEscapingBorrow(
  VariableSymbol const &sym, VariableSymbol const &named, Ast const &value_ast, Ast const &move_ast,
  const bool moves_value, SymbolMemoryOptions const &options, ScopeManager const &sm,
  CompilerMetaData const &meta) -> void {
  if (not options.CheckMove) { return; }
  auto const *const scope = sm.CurrentScope;
  auto &loans = memory_state::LoansOf(*scope);

  // Check we aren't trying to move a value something still
  // holds a loan of: the holder would be left pointing at
  // nothing, if it is used again ("ConflictWith").
  if (moves_value) { borrows::ConflictWithLoansOn(loans, sym, move_ast, sm); }

  // Copying a value out reads it, which a "&mut" loan of it
  // rules out just as it rules out borrowing it: the holder
  // may be writing to it. Only a name or an attribute path
  // reads the memory itself; a call, index or slice off it
  // is checked against the loans as the call it is.
  const auto reads_memory = value_ast.To<IdentifierAst>() != nullptr or regions::IsAttr(value_ast, sm);
  if (not moves_value and reads_memory) {
    borrows::CheckAgainstLoans(regions::PlaceAtOf(value_ast, *scope, meta), false, loans, {}, value_ast, sm);
  }

  // Check we aren't trying to move the holder of a loan out of
  // the frame. It keeps the borrows alive, so moving it where
  // its loans cannot follow propagates them out of the frame
  // that owns the borrowed values. Moved within the frame, the
  // receiver takes the loans over ("TransferLoans"). Escaping
  // is still fine for a holder that is itself a borrow (a
  // pattern binding "&val", an index borrow, a borrow a
  // generator yielded), which a callee cannot keep, and for
  // loans a generator's yields hold of it, which stays here.
  const auto is_borrow = named.IsBorrow();

  // A borrow binding passed on somewhere other than a call (which holds it only while it runs) - a block's or a
  // branch's result - leaves its loans with nothing tracking where the borrow went: they are live from here on.
  // Handed on by name ("let z = b"), the loans move to the new holder and are tracked again ("TransferLoans").
  // A view ("b" narrowed inside "case b of { is &mut S32(..) }") is its owner here, so its owner's loans are the ones
  // passed on. The binding itself is what is passed on.
  const auto passes_on = options.MarkMoves and value_ast.To<IdentifierAst>() != nullptr;
  if (passes_on and is_borrow and move_ast.To<FunctionCallArgumentAst>() == nullptr) {
    for (auto &loan : loans) {
      if (loan.Holder == &sym) { loan.Escaped = true; }
    }
  }
  if (options.Dest == MoveDest::kEscapes and moves_value and not is_borrow
    and HoldsOwnLoans(loans, sym)) {
    Raise<errors::SppMovingEscapingBorrowedMemoryError>(ERR_ARGS(*sym.Name, move_ast));
  }
}

/// [CHECKED]
auto spp::analyse::utils::mem_utils::RaiseIfInconsistent(
  VariableSymbol const &sym, Ast const &usage, SymbolMemoryOptions const &options, Scope const &scope,
  CompilerMetaData const &meta) -> void {
  auto const &state = memory_state::StateOf(scope, sym);
  if (const auto maybe = state.MaybeInit; maybe.has_value()) {
    Raise<errors::SppInconsistentlyInitializedMemoryUseError>(
      ERR_ARGS(usage, *maybe->First, *maybe->Other, "initialized"));
  }

  // A check of the value's presence alone (the object a member is read off) leaves its parts to the read itself.
  if (options.CheckPartialMove and not state.MaybePartialMoves.empty()) {
    const auto used = regions::PlaceOf(usage, scope, meta);
    for (auto const &[part, paths] : state.MaybePartialMoves) {
      const auto reaches = not used.has_value()
        or regions::Relate(*used, *part.Of) != regions::MemRegionRelation::Disjoint;
      RaiseIf<errors::SppInconsistentlyInitializedMemoryUseError>(
        reaches, ERR_ARGS(usage, *paths.First, *paths.Other, "partially moved"));
    }
  }

  // A loan of it, or one it holds, on only some of the paths that met.
  for (auto const &loan : memory_state::LoansOf(scope)) {
    const auto involved = loan.Holder == &sym or memory_state::RootOf(loan) == &sym;
    if (involved and loan.Maybe.has_value() and not loan.Pending) {
      Raise<errors::SppInconsistentlyEscapingBorrows>(ERR_ARGS(usage, *loan.Maybe->First, *loan.Maybe->Other));
    }
  }
}

auto spp::analyse::utils::mem_utils::HoldsOwnLoans(
  memory_state::LoanSet const &loans, VariableSymbol const &sym) -> bool {
  return genex::any_of(loans, [&](auto const &loan) {
    return loan.Holder == &sym and not loan.Pending and not loan.Yielded;
  });
}

auto spp::analyse::utils::mem_utils::LiteralElements(
  ExpressionAst &value) -> Opt<Vec<ExpressionAst*>> {
  auto elems = Vec<ExpressionAst*>();
  if (const auto arr = value.To<ArrayLiteralRepeatedElementAst>(); arr != nullptr) { elems.emplace_back(arr->Elem.get()); }
  else if (const auto arr = value.To<ArrayLiteralExplicitElementsAst>(); arr != nullptr) {
    for (auto &&x : arr->Elems) { elems.emplace_back(x.get()); }
  }
  else if (const auto tup = value.To<TupleLiteralAst>(); tup != nullptr) {
    for (auto &&x : tup->Elems) { elems.emplace_back(x.get()); }
  }
  else { return Nullopt; }
  return elems;
}

auto spp::analyse::utils::mem_utils::ValidateSymbolMemory(
  ExpressionAst &value_ast, Ast const &move_ast, ScopeManager &sm,
  CompilerMetaData &meta, SymbolMemoryOptions const &options) -> void {
  // For tuple and array literals, recursively analyse each
  // element, with all checks enabled, except the pass-through
  // "MarkMoves".
  if (const auto elems = LiteralElements(value_ast); elems.has_value()) {
    for (auto *const x : *elems) {
      ValidateSymbolMemory(*x, move_ast, sm, meta, {.MarkMoves = options.MarkMoves, .Dest = options.Dest});
    }
    return;
  }

  // "(x)" is "x" ("asts::Unparenthesised"): moving it moves "x".
  if (const auto paren = value_ast.To<asts::ParenthesisedExpressionAst>(); paren != nullptr) {
    ValidateSymbolMemory(*paren->Expr, move_ast, sm, meta, options);
    return;
  }

  // A spread in a tuple literal ("(..t)") moves the tuple it spreads.
  if (const auto spread = value_ast.To<SpreadExpressionAst>(); spread != nullptr) {
    ValidateSymbolMemory(*spread->Expr, move_ast, sm, meta, options);
    return;
  }

  // Get the symbol representing the outermost part of the
  // expression being moved. Non-symbolic => temporary value.
  auto [var_sym, var_scope] = sm.CurrentScope->FindVarSymbolOutermost(value_ast);
  if (var_sym == nullptr) { return; }

  // A view ("regions::IsView", an "is" binding) is a name for a part
  // of its owner: what is read or moved is that part of the owner, so
  // the owner is what is checked and marked, at the place the view
  // resolves to. A variant's payload is addressed through the member
  // it holds ("o.<Some[T]>.val"); a path into a variant that names no
  // member cannot be followed, so using it uses the variant whole.
  // A view reached through a borrow (a borrowed member: "case a of {
  // is &A(..) }") is behind that borrow, though its owner is not.
  // Used whole, though, such a view is the borrow itself, held in its
  // owner: moving it moves the borrow out of the owner, which is
  // behind a borrow only if the owner is reached through one.
  auto view_place = Opt<regions::Place>();
  auto const &named = *var_sym;
  const auto moves_borrow_whole = regions::IsView(*var_sym) and value_ast.To<IdentifierAst>() != nullptr
    and value_ast.InferTypeRef(sm, meta).IsBorrowed();
  auto const *where_borrowed = moves_borrow_whole ? nullptr : var_sym->MemInfo->AstBorrowed;
  for (auto const *link = var_sym; where_borrowed == nullptr and regions::IsView(*link); link = link->ViewRoot) {
    where_borrowed = link->ViewRoot->MemInfo->AstBorrowed;
  }
  if (regions::IsView(*var_sym)) {
    view_place = regions::PlaceOf(value_ast, *sm.CurrentScope, meta);
    if (not view_place.has_value()) {
      auto *root = var_sym;
      while (regions::IsView(*root)) { root = root->ViewRoot; }
      view_place = regions::Place{.Root = root};
    }
    var_sym = view_place->Root;
    var_scope = var_sym->ScopeDefinedIn;
    const auto root_ref = var_sym->TypeRefIn(*var_scope);
    if (not view_place->Steps.empty() and type_predicates::IsTypeVariant(root_ref, *var_scope)
      and not type_members::VariantMemberAt(root_ref, view_place->Steps.front().Name, *var_scope).has_value()) {
      view_place->Steps.clear();
    }
  }
  const auto names_whole = view_place.has_value()
    ? view_place->Steps.empty()
    : value_ast.To<IdentifierAst>() != nullptr;

  // A holder used again after a conflict with one of its
  // loans means the loan was live then (M9.2).
  borrows::RaiseIfConflictedUse(*var_sym, *sm.CurrentScope);

  // A borrow is used up by name like any value that is not "Copy" ("TypeRef::IsCopy"): the variable itself (a borrow
  // parameter, or a binding that borrows, "is A(&n)") or a part that is one (an element of a borrowed pack, "xs.0" for
  // "..xs: &Ts"; a field never is one).
  const auto value_ref = value_ast.InferTypeRef(sm, meta);
  const auto outer_is_copyable = not var_sym->IsBorrow() and var_sym->TypeRefIn(*var_scope).IsCopy();
  const auto partial_is_copyable = value_ref.IsCopy();

  // A move only occurs when the value is an identifier that's
  // not copyable, or a field that's not copyable (ie overall
  // not partially copyable).
  // A view's own type says whether reading it copies: a "Copy"
  // payload of a variant that is not "Copy" is copied out of it.
  const auto moves_value = names_whole and not view_place.has_value()
    ? not outer_is_copyable
    : not partial_is_copyable;

  // Check for inconsistent memory states (from branching),
  // deferred values being moved, general moves, escaping
  // borrows being moved.
  RaiseIfInconsistent(*var_sym, value_ast, options, *sm.CurrentScope, meta);
  RaiseIfMoved(*var_sym, value_ast, *sm.CurrentScope);
  RaiseIfBadEscapingBorrow(*var_sym, named, value_ast, move_ast, moves_value, options, sm, meta);

  // Check we aren't trying to move a comptime constant
  // (unless copyable). Every use builds the constant again, so
  // what it owns would be owned twice; a borrow owns nothing (one
  // held by a "cmp" points at constant data), so using it up is
  // fine ("cmp x: S32 or &StrView", "x" narrowed to "&StrView").
  if (options.CheckMove and moves_value and var_sym->IsCompTime() and not value_ref.IsBorrowed()) {
    Raise<errors::SppMovingCompTimeConstantMemoryError>(ERR_ARGS(value_ast, move_ast));
  }

  // Check the symbol doesn't have any outstanding partial
  // moves: moving a partially moved object, or naming a part
  // moved out of it.
  auto const &state = memory_state::StateOf(*sm.CurrentScope, *var_sym);
  if (options.CheckPartialMove and not state.PartialMoves.empty() and names_whole) {
    Raise<errors::SppPartiallyInitializedMemoryUseError>(
      ERR_ARGS(value_ast, *state.AstLastInitialization, *state.PartialMoves.front().Site));
  }
  else if (options.CheckPartialMove and not state.PartialMoves.empty()) {
    // "Contains" covers the move naming the place exactly
    // as well as the move naming something the place sits
    // inside of. Writing "o.inner.val" puts the first back
    // but cannot put "o.inner" back, so a write keeps only
    // the second.
    const auto place = view_place.has_value() ? view_place : regions::PlaceOf(value_ast, *sm.CurrentScope, meta);
    const auto overlaps = state.PartialMoves
      | genex::views::filter([&](auto const &x) {
        return place.has_value()
          and regions::Relate(*x.Of, *place) == regions::MemRegionRelation::Contains
          and (not options.IsPlaceWritten or x.Of->Steps.size() < place->Steps.size());
      })
      | genex::to<Vec>();
    if (not overlaps.empty()) {
      Raise<errors::SppUninitializedMemoryUseError>(
        ERR_ARGS(value_ast, *state.AstLastInitialization, *overlaps.front().Site));
    }
  }

  // Check the symbol isn't being moved from a borrowed
  // context.
  if (options.CheckMoveFromBorrowedCtx and where_borrowed != nullptr
    and (view_place.has_value() or value_ast.To<IdentifierAst>() == nullptr) and not partial_is_copyable) {
    Raise<errors::SppMoveFromBorrowedMemoryError>(ERR_ARGS(value_ast, *where_borrowed, *where_borrowed));
  }

  // Mark what was taken: the whole symbol, or the part of it named
  // (a view's owner, at the place the view resolves to, above).
  if (options.MarkMoves and moves_value and names_whole) {
    memory_state::StateOf(*sm.CurrentScope, *var_sym).MovedBy(value_ast);
  }
  else if (options.MarkMoves and moves_value) {
    const auto place = view_place.has_value()
      ? regions::PlaceAt(value_ast, view_place)
      : regions::PlaceAtOf(value_ast, *sm.CurrentScope, meta);
    memory_state::StateOf(*sm.CurrentScope, *var_sym).PartMovedBy(place);
  }
}

auto spp::analyse::utils::mem_utils::TakeApart(
  VariableSymbol const &sym, Ast const &place, Ast const &by,
  const bool disarms, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  // A view ("regions::IsView") is taken apart in its owner: the place
  // resolves to the owner's ("o.<Some[T]>.val"), which is what is marked.
  const auto region = regions::PlaceOf(place, *sm.CurrentScope, meta);
  auto const &owner = region.has_value() ? *region->Root : sym;
  auto &state = memory_state::StateOf(*sm.CurrentScope, owner);
  if (region.has_value() and not regions::FirstUnaccountedPart(owner, *region, sm).empty()) {
    if (disarms) { state.TakenApartAt(regions::PlaceAt(place, region)); }
    return;
  }
  const auto whole = region.has_value() ? region->Steps.empty() : place.To<IdentifierAst>() != nullptr;
  if (whole) { state.MovedBy(by); }
  else { state.PartMovedBy(regions::PlaceAt(place, region)); }
}

/// [CHECKED]
auto spp::analyse::utils::mem_utils::RaiseIfMoved(
  VariableSymbol const &sym, Ast const &use, Scope const &scope) -> void {
  // Held on only some of the paths that met is not held either.
  auto const &state = memory_state::StateOf(scope, sym);
  const auto maybe = state.MaybeInit;
  RaiseIf<errors::SppInconsistentlyInitializedMemoryUseError>(
    maybe.has_value(),
    ERR_ARGS(use, *maybe->First, *maybe->Other, "initialized"));

  // Get where it was moved (by ast). If it is not moved, return.
  const auto where_moved = state.AstMoved;
  if (where_moved == nullptr) { return; }

  // Otherwise, get where it was initialised (prior to
  // being moved), and raise an error with the original
  // initialisation location, and the move location.
  const auto where_init = state.AstLastInitialization;
  Raise<errors::SppUninitializedMemoryUseError>(
    ERR_ARGS(use, *where_init, *where_moved));
}

auto spp::analyse::utils::mem_utils::AssignmentTargetSymbol(
  Scope const &scope, CompilerMetaData const &meta) -> VariableSymbol* {
  // Get the assignment target symbol off of the meta
  // context.
  if (meta.AssignmentTarget == nullptr) { return nullptr; }
  const auto declaring = meta.AssignmentTargetSymbol;

  // If not present, and an assignment target is, try
  // and query it off the scope.
  return declaring != nullptr and declaring->Name->NameId() == meta.AssignmentTarget->NameId()
    ? declaring
    : scope.FindVarSymbolOutermost(*meta.AssignmentTarget).first;
}

auto spp::analyse::utils::mem_utils::IsBeingDeclared(
  Opt<VariableSymbol const&> holder, CompilerMetaData const &meta) -> bool {
  return holder.has_value() and ToPtr(holder) == meta.AssignmentTargetSymbol;
}

auto spp::analyse::utils::mem_utils::ReturnTarget(
  const std::size_t pos) -> Shared<IdentifierAst> {
  return MakeShared<IdentifierAst>(pos, "$ret");
}

auto spp::analyse::utils::mem_utils::IntoReturn(
  CompilerMetaData const &meta) -> bool {
  return meta.AssignmentTarget != nullptr and meta.AssignmentTarget->Val == "$ret";
}

auto spp::analyse::utils::mem_utils::WholeParts(
  asts::ExpressionAst const &value) -> Vec<asts::ExpressionAst const*> {
  auto parts = Vec<asts::ExpressionAst const*>();
  const auto add = [&](this auto const &self, asts::ExpressionAst const &part) -> void {
    if (auto const *const paren = part.To<asts::ParenthesisedExpressionAst>(); paren != nullptr) {
      self(*paren->Expr);
      return;
    }
    if (auto const *const tup = part.To<asts::TupleLiteralAst>(); tup != nullptr) {
      for (auto const &elem : tup->Elems) { self(*elem); }
      return;
    }
    if (auto const *const arr = part.To<asts::ArrayLiteralExplicitElementsAst>(); arr != nullptr) {
      for (auto const &elem : arr->Elems) { self(*elem); }
      return;
    }
    if (auto const *const arr = part.To<asts::ArrayLiteralRepeatedElementAst>(); arr != nullptr) {
      self(*arr->Elem);
      return;
    }
    if (auto const *const spread = part.To<asts::SpreadExpressionAst>(); spread != nullptr) {
      self(*spread->Expr);
      return;
    }
    if (auto const *const obj = part.To<asts::ObjectInitializerAst>(); obj != nullptr) {
      for (auto const &arg : obj->ArgGroup->Args) { self(*arg->Val); }
      return;
    }
    parts.emplace_back(&part);
  };
  add(value);
  return parts;
}

auto spp::analyse::utils::mem_utils::HoldersMovedIn(
  asts::ExpressionAst const &value, Scope const &scope) -> Vec<VariableSymbol*> {
  auto holders = Vec<VariableSymbol*>();
  if (memory_state::LoansOf(scope).empty()) { return holders; }
  for (auto const *part : WholeParts(value)) {
    if (part->To<asts::IdentifierAst>() == nullptr) { continue; }
    if (const auto [from, _] = scope.FindVarSymbolOutermost(*part); from != nullptr) { holders.emplace_back(from); }
  }
  return holders;
}

auto spp::analyse::utils::mem_utils::RequireNoLoansLeave(
  asts::ExpressionAst const &value, asts::Ast const &site, ScopeManager const &sm) -> void {
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  if (loans.empty()) { return; }
  for (auto const *part : WholeParts(value)) {
    const auto [sym, _] = sm.CurrentScope->FindVarSymbolOutermost(*part);
    if (sym == nullptr or sym->IsBorrow()) { continue; }
    if (not HoldsOwnLoans(loans, *sym)) { continue; }
    auto const *const type = sym->TypeRefIn(*sm.CurrentScope).Symbol;
    RaiseIf<errors::SppMovingEscapingBorrowedMemoryError>(
      type == nullptr or type->CanHoldBorrows(), ERR_ARGS(*sym->Name, site));
  }
}
