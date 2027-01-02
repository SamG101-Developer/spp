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
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.identifier_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.spread_expression_ast;
import spp.asts.type_ast;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, SpreadExpressionAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::mem_utils {
  namespace {
    /// What an expression uses the memory of. A view ("regions::IsView", an
    /// "is" binding) is a name for a part of its owner, so the owner is what is
    /// checked and marked, at the place the view resolves to.
    struct UsedValue {
      /// The variable whose memory it is: the one named, or a view's owner.
      VariableSymbol *Sym;

      /// The variable written.
      VariableSymbol const *Named;

      /// Where "Sym" is defined.
      Scope const *DefinedIn;

      /// The part of the owner a view is, or a part of the view.
      Opt<regions::Place> ViewPlace;

      /// The borrow it is reached through, if any.
      Ast const *WhereBorrowed;

      /// Whether all of "Sym" is used, not a part of it.
      bool IsWhole;
    };
  }

  /// "value" without what does not change whose memory it uses: "(x)" is "x",
  /// and a spread in a literal ("(..t)") moves the tuple it spreads.
  static auto Unwrapped(
    ExpressionAst &value) -> ExpressionAst&;

  /// What "value" uses the memory of, or none for a temporary.
  static auto UsedValueOf(
    ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> Opt<UsedValue>;

  /// The place "value", which is "used", names.
  static auto PlaceOfUse(
    UsedValue const &used, ExpressionAst const &value, Scope const &scope,
    CompilerMetaData const &meta) -> Opt<regions::Place>;

  /// Raise if "value" uses a variable a part was moved off whole, or a part of
  /// it that was moved.
  static auto RaiseIfPartsMoved(
    UsedValue const &used, ExpressionAst const &value, SymbolMemoryOptions const &options, Scope const &scope,
    CompilerMetaData const &meta) -> void;

  /// Whether "sym" holds a loan of its own, not one a generator's yield
  /// gave it (which stays with the generator's frame).
  static auto HoldsOwnLoans(
    loan_utils::LoanSet const &loans, VariableSymbol const &sym) -> bool;

  /// Raise if using "sym" here breaks a loan: one of it (held by
  /// a coroutine, a future, a closure, or the binding a yielded
  /// or indexed borrow went to), or one it holds itself. "named" is
  /// what the use names: "sym" itself, or a view of it, whose being
  /// a borrow is what says one is passed on.
  static auto RaiseIfBadEscapingBorrow(
    VariableSymbol const &sym, VariableSymbol const &named, Ast const &value_ast, asts::Site move_ast,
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
  VariableSymbol const &sym, VariableSymbol const &named, Ast const &value_ast, const asts::Site move_ast,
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
  if (passes_on and is_borrow and asts::AstAs<FunctionCallArgumentAst>(move_ast.Node) == nullptr) {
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
      ERR_ARGS(usage, maybe->First, maybe->Other, "initialized"));
  }

  // A check of the value's presence alone (the object a member is read off) leaves its parts to the read itself.
  if (options.CheckPartialMove and not state.MaybePartialMoves.empty()) {
    const auto used = regions::PlaceOf(usage, scope, meta);
    for (auto const &[part, paths] : state.MaybePartialMoves) {
      const auto reaches = not used.has_value()
        or regions::Relate(*used, *part.Of) != regions::MemRegionRelation::Disjoint;
      RaiseIf<errors::SppInconsistentlyInitializedMemoryUseError>(
        reaches, ERR_ARGS(usage, paths.First, paths.Other, "partially moved"));
    }
  }

  // A loan of it, or one it holds, on only some of the paths that met.
  for (auto const &loan : memory_state::LoansOf(scope)) {
    const auto involved = loan.Holder == &sym or loan_utils::RootOf(loan) == &sym;
    if (involved and loan.Maybe.has_value()) {
      Raise<errors::SppInconsistentlyEscapingBorrows>(ERR_ARGS(usage, loan.Maybe->First, loan.Maybe->Other));
    }
  }
}

auto spp::analyse::utils::mem_utils::HoldsOwnLoans(
  loan_utils::LoanSet const &loans, VariableSymbol const &sym) -> bool {
  return genex::any_of(loans, [&](auto const &loan) {
    return loan.Holder == &sym and not loan.Yielded;
  });
}

auto spp::analyse::utils::mem_utils::Unwrapped(
  ExpressionAst &value) -> ExpressionAst& {
  if (const auto paren = value.To<asts::ParenthesisedExpressionAst>(); paren != nullptr) {
    return Unwrapped(*paren->Expr);
  }
  if (const auto spread = value.To<SpreadExpressionAst>(); spread != nullptr) {
    return Unwrapped(*spread->Expr);
  }
  return value;
}

auto spp::analyse::utils::mem_utils::UsedValueOf(
  ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> Opt<UsedValue> {
  const auto [sym, scope] = sm.CurrentScope->FindVarSymbolOutermost(value);
  if (sym == nullptr) { return Nullopt; }
  const auto is_name = value.To<IdentifierAst>() != nullptr;
  auto used = UsedValue{
    .Sym = sym, .Named = sym, .DefinedIn = scope, .ViewPlace = Nullopt,
    .WhereBorrowed = sym->MemInfo->AstBorrowed, .IsWhole = is_name};
  if (not regions::IsView(*sym)) { return used; }

  // A view reached through a borrow (a borrowed member: "case a of
  // { is &A(..) }") is behind that borrow, though its owner is not.
  // Used whole, though, such a view is the borrow itself, held in
  // its owner: moving it moves the borrow out of the owner, which is
  // behind a borrow only if the owner is reached through one.
  if (is_name and value.InferTypeRef(sm, meta).IsBorrowed()) { used.WhereBorrowed = nullptr; }
  for (auto const *link = sym; used.WhereBorrowed == nullptr and regions::IsView(*link); link = link->ViewRoot) {
    used.WhereBorrowed = link->ViewRoot->MemInfo->AstBorrowed;
  }

  // A view with no place of its own uses its owner whole.
  used.ViewPlace = regions::PlaceOf(value, *sm.CurrentScope, meta);
  if (not used.ViewPlace.has_value()) {
    auto *root = sym;
    while (regions::IsView(*root)) { root = root->ViewRoot; }
    used.ViewPlace = regions::Place{.Root = root, .Steps = {}};
  }
  used.Sym = used.ViewPlace->Root;
  used.DefinedIn = used.Sym->ScopeDefinedIn;

  // A variant's payload is addressed through the member it holds
  // ("o.<Some[T]>.val"). A path into a variant that names no member
  // cannot be followed, so using it uses the variant whole.
  auto &steps = used.ViewPlace->Steps;
  const auto owner = used.Sym->TypeRefIn(*used.DefinedIn);
  if (not steps.empty() and type_predicates::IsTypeVariant(owner, *used.DefinedIn)
    and not type_members::VariantMemberAt(owner, steps.front().Name, *used.DefinedIn).has_value()) {
    steps.clear();
  }
  used.IsWhole = steps.empty();
  return used;
}

auto spp::analyse::utils::mem_utils::PlaceOfUse(
  UsedValue const &used, ExpressionAst const &value, Scope const &scope,
  CompilerMetaData const &meta) -> Opt<regions::Place> {
  return used.ViewPlace.has_value() ? used.ViewPlace : regions::PlaceOf(value, scope, meta);
}

auto spp::analyse::utils::mem_utils::RaiseIfPartsMoved(
  UsedValue const &used, ExpressionAst const &value, SymbolMemoryOptions const &options, Scope const &scope,
  CompilerMetaData const &meta) -> void {
  auto const &state = memory_state::StateOf(scope, *used.Sym);
  if (not options.CheckPartialMove or state.PartialMoves.empty()) { return; }
  if (used.IsWhole) {
    Raise<errors::SppPartiallyInitializedMemoryUseError>(
      ERR_ARGS(value, state.AstLastInitialization, state.PartialMoves.front().Site));
  }

  // "Contains" covers the move naming the place exactly
  // as well as the move naming something the place sits
  // inside of. Writing "o.inner.val" puts the first back
  // but cannot put "o.inner" back, so a write keeps only
  // the second.
  const auto place = PlaceOfUse(used, value, scope, meta);
  if (not place.has_value()) { return; }
  for (auto const &moved : state.PartialMoves) {
    RaiseIf<errors::SppUninitializedMemoryUseError>(
      regions::Relate(*moved.Of, *place) == regions::MemRegionRelation::Contains
      and (not options.IsPlaceWritten or moved.Of->Steps.size() < place->Steps.size()),
      ERR_ARGS(value, state.AstLastInitialization, moved.Site));
  }
}

auto spp::analyse::utils::mem_utils::ValidateSymbolMemory(
  ExpressionAst &value_ast, const asts::Site move_ast, ScopeManager &sm,
  CompilerMetaData &meta, SymbolMemoryOptions const &options) -> void {
  // Nothing named is a temporary, which no later use can reach.
  auto &value = Unwrapped(value_ast);
  const auto used = UsedValueOf(value, sm, meta);
  if (not used.has_value()) { return; }
  auto &sym = *used->Sym;
  auto const &scope = *sm.CurrentScope;

  // A holder used again after a conflict with one of its
  // loans means the loan was live then (M9.2).
  borrows::RaiseIfConflictedUse(sym, scope);

  // Naming a variable moves it unless its type is "Copy", and naming a part moves that part unless the part's is. A
  // borrow is used up by name like any value that is not "Copy" ("TypeRef::IsCopy"): the variable itself (a borrow
  // parameter, or a binding that borrows, "is A(&n)") or a part that is one (an element of a borrowed pack, "xs.0" for
  // "..xs: &Ts"; a field never is one). A view's own type says whether reading it copies: a "Copy" payload of a variant
  // that is not "Copy" is copied out of it.
  const auto type = value.InferTypeRef(sm, meta);
  const auto moves_value = used->IsWhole and not used->ViewPlace.has_value()
    ? sym.IsBorrow() or not sym.TypeRefIn(*used->DefinedIn).IsCopy()
    : not type.IsCopy();

  RaiseIfInconsistent(sym, value, options, scope, meta);
  RaiseIfMoved(sym, value, scope);
  RaiseIfBadEscapingBorrow(sym, *used->Named, value, move_ast, moves_value, options, sm, meta);

  // Check we aren't trying to move a comptime constant
  // (unless copyable). Every use builds the constant again, so
  // what it owns would be owned twice; a borrow owns nothing (one
  // held by a "cmp" points at constant data), so using it up is
  // fine ("cmp x: S32 or &StrView", "x" narrowed to "&StrView").
  if (options.CheckMove and moves_value and sym.IsCompTime() and not type.IsBorrowed()) {
    Raise<errors::SppMovingCompTimeConstantMemoryError>(ERR_ARGS(value, move_ast));
  }

  RaiseIfPartsMoved(*used, value, options, scope, meta);

  // Check a part isn't being moved from a borrowed context.
  const auto is_part = used->ViewPlace.has_value() or not used->IsWhole;
  if (options.CheckMoveFromBorrowedCtx and used->WhereBorrowed != nullptr and is_part and not type.IsCopy()) {
    Raise<errors::SppMoveFromBorrowedMemoryError>(ERR_ARGS(value, *used->WhereBorrowed, *used->WhereBorrowed));
  }

  // Mark what was taken: the whole symbol, or the part of it named.
  if (not options.MarkMoves or not moves_value) { return; }
  auto &state = memory_state::StateOf(scope, sym);
  if (used->IsWhole) { state.MovedBy(value); }
  else { state.PartMovedBy(regions::PlaceAt(value, PlaceOfUse(*used, value, scope, meta))); }
}

auto spp::analyse::utils::mem_utils::MoveIntoBuild(
  ExpressionAst &value, const asts::Site by, ScopeManager &sm, CompilerMetaData &meta,
  SymbolMemoryOptions const &options) -> void {
  ValidateSymbolMemory(value, by, sm, meta, options);
  auto *const flow = memory_state::FlowOf(*sm.CurrentScope);
  if (flow == nullptr or meta.InCompTimeValue) { return; }
  if (const auto type = value.InferTypeRef(sm, meta); type.IsMoveOnly()) {
    flow->InBuilds.push_back({.Value = &value, .Type = MakeShared<analyse::scopes::TypeRef>(type)});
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
    ERR_ARGS(use, maybe->First, maybe->Other, "initialized"));

  // Get where it was moved (by ast). If it is not moved, return.
  const auto where_moved = state.AstMoved;
  if (where_moved == nullptr) { return; }

  // Otherwise, get where it was initialised (prior to
  // being moved), and raise an error with the original
  // initialisation location, and the move location.
  const auto where_init = state.AstLastInitialization;
  Raise<errors::SppUninitializedMemoryUseError>(
    ERR_ARGS(use, where_init, where_moved));
}

auto spp::analyse::utils::mem_utils::PassLoans(
  ExpressionAst &value_ast, ScopeManager &sm, CompilerMetaData &meta) -> void {
  auto &value = Unwrapped(value_ast);
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  if (meta.Value == nullptr or loans.empty()) { return; }
  const auto [named, _] = sm.CurrentScope->FindVarSymbolOutermost(value);
  if (named == nullptr) { return; }

  // A view by value ("x" narrowed by "case x of { is Some[T](..) }") is a part of its owner, which holds the loans.
  auto const *sym = named;
  while (regions::IsView(*sym) and not sym->IsBorrow()) { sym = sym->ViewRoot; }

  if (meta.Value->Leaves) {
    if (sym->IsBorrow() or not HoldsOwnLoans(loans, *sym)) { return; }
    auto const *const type = sym->TypeRefIn(*sm.CurrentScope).Symbol;
    RaiseIf<errors::SppMovingEscapingBorrowedMemoryError>(
      type == nullptr or type->CanHoldBorrows(), ERR_ARGS(*sym->Name, meta.Value->Into));
    return;
  }

  auto *const holder = meta.Value->Holder;
  if (holder == nullptr or holder == sym) { return; }
  const auto ref = value.InferTypeRef(sm, meta);
  if (sym != named) {
    if (not ref.IsBorrowed() and ref.CanHoldBorrows()) { loan_utils::ShareLoans(loans, *sym, *holder); }
  }
  else if (value.To<IdentifierAst>() != nullptr) {
    loan_utils::FollowValue(loans, *sym, *holder, sym->IsBorrow() or not ref.IsCopy());
  }
  else if (regions::IsAttr(value, sm)) {
    if (not ref.IsBorrowed() and ref.Symbol != nullptr and not ref.CanHoldBorrows()) { return; }
    const auto place = regions::PlaceOf(value, *sm.CurrentScope, meta);
    if (place.has_value()) { loan_utils::ShareLoans(loans, *place->Root, *holder); }
  }
}

auto spp::analyse::utils::mem_utils::EndYields(
  VariableSymbol const &gen, const asts::Site by, ScopeManager const &sm) -> void {
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto ended = Vec<VariableSymbol*>();
  for (auto const &loan : loans) {
    if (loan.Yielded and loan_utils::RootOf(loan) == &gen and not genex::contains(ended, loan.Holder)) {
      ended.emplace_back(loan.Holder);
    }
  }
  for (auto *const holder : ended) {
    memory_state::StateOf(*sm.CurrentScope, *holder).MovedBy(by);
    loan_utils::ReleaseLoans(loans, *holder);
  }
}

auto spp::analyse::utils::mem_utils::HoldYield(
  VariableSymbol const &gen, ExpressionAst &gen_ast, scopes::TypeRef const &yield, scopes::TypeRef const &result,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Only what the yield went to holds it: a borrow, or a binding that can hold this resume's own result ("&Str or
  // GenDone" from a "Gen", or a wider variant of it). One set around this resume that cannot ("f(&mut g.res().a, x)",
  // whose result is "x") holds nothing of it.
  auto *const holder = meta.Value != nullptr ? meta.Value->Holder : nullptr;
  if (holder == nullptr) { return; }
  auto const &scope = *sm.CurrentScope;
  if (not holder->IsBorrow() and (result.Id == nullptr or not type_compare::Assignable(
    holder->TypeRefIn(scope).WithoutConvention(), result.WithoutConvention(), scope, scope))) { return; }

  auto &loans = memory_state::LoansOf(scope);
  if (yield.IsBorrowed()) {
    // The yield is reached through the generator, an opaque step into it.
    auto yielded = regions::PlaceAtOf(gen_ast, scope, meta);
    if (yielded.Of.has_value()) { yielded.Of->Steps.push_back(regions::ResStep()); }
    loan_utils::Lend(loans, loan_utils::Loan{
      .Borrowed = std::move(yielded), .IsMut = yield.Conv == asts::ConventionTag::MUT,
      .Holder = holder, .Yielded = true});
  }
  else if (yield.CanHoldBorrows()) { loan_utils::ShareLoans(loans, gen, *holder); }
}

auto spp::analyse::utils::mem_utils::EndFuture(
  VariableSymbol const &future, scopes::TypeRef const &result, ScopeManager const &sm,
  CompilerMetaData const &meta) -> void {
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto *const holder = meta.Value != nullptr ? meta.Value->Holder : nullptr;
  if (holder != nullptr and result.CanHoldBorrows()) { loan_utils::TransferLoans(loans, future, *holder, false); }
  else { loan_utils::ReleaseLoans(loans, future); }
}
