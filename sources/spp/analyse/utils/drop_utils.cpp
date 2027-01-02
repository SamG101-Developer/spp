module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.drop_utils;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.annotation_ast;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.loop_conditional_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.interner;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, LoopConditionalExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::drop_utils {
  using overload_resolution::FnOverload;

  /// Whether "sym" still owns a value nothing has taken, on some
  /// path at least, in "state" (one path's state of it): an owned
  /// local (or "$" temporary) of a move-only type, initialised, and
  /// not taken apart whole.
  static auto IsOwnedIn(
    VariableSymbol const &sym, memory_state::MemoryState const &state, ScopeManager const &sm) -> bool;

  /// The paths of the parts of a value of type "root" outside every one
  /// of "keep" (field names, and a variant's member steps,
  /// "type_members::VariantMemberStep"): with them counted as moved,
  /// destroying the value destroys only the parts in "keep".
  static auto PathsOutside(
    TypeRef const &root, Scope const &scope, Vec<Vec<spp::utils::InternedId>> const &keep)
    -> Vec<Vec<spp::utils::InternedId>>;

  /// Where paths meet, what the path whose state of "sym" is "path"
  /// still holds of what they disagree about, for that path to drop at
  /// its end: none unless "sym" is one of "owners" and the paths
  /// disagree about it (the whole, or parts of it: only those parts are
  /// dropped). "at" is where, for an error.
  static auto OwnedOnJoinPath(
    VariableSymbol const &sym, memory_state::MemoryState const &joined, memory_state::MemoryState const &path,
    Map<VariableSymbol const*, Scope const*> const &owners, asts::Site at,
    ScopeManager &sm, CompilerMetaData &meta) -> Opt<OwnedValue>;


  /// The places in "taken_apart" at or under "prefix" (field-name
  /// steps), as paths from it: the empty path is "prefix" itself.
  static auto TakenApartPathsUnder(
    Vec<regions::PlaceAt> const &taken_apart, Vec<regions::PlaceStep> const &prefix)
    -> Vec<Vec<spp::utils::InternedId>>;

  /// The parts gone from a value in "state": those moved on every path,
  /// and those moved on only some, which the others dropped where they
  /// met ("OwnedOnJoinPath"), so they are gone on every path after.
  static auto PartsGone(
    memory_state::MemoryState const &state) -> Vec<regions::PlaceAt>;

  /// Raise if a part gone from "sym" (in "state", "PartsGone") stranded
  /// a value with a destructor of its own: taking something from
  /// inside a value leaves that value unable to be destroyed. Every
  /// place a move reached through is asked, not only "sym":
  /// "o.inner.val" strands "o.inner" even when "o" has no "drop".
  static auto CheckDestructorStillReachable(
    VariableSymbol const &sym, memory_state::MemoryState const &state, asts::Site exit_point,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// "CheckDestructorStillReachable" for the place "prefix" in a value of
  /// type "root" ("OwnedBeforeWrite" over a field): each move in "gone"
  /// under it, relative to it.
  static auto RaiseIfGoneStrands(
    TypeRef const &root, Vec<regions::PlaceAt> const &gone, Vec<regions::PlaceStep> const &prefix,
    Vec<Vec<spp::utils::InternedId>> const &taken_apart, asts::Site exit_point,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Whether "whole" begins with "prefix".
  template <typename T>
  static auto StartsWith(
    Vec<T> const &whole, Vec<T> const &prefix) -> bool {
    return whole.size() >= prefix.size() and std::equal(prefix.begin(), prefix.end(), whole.begin());
  }

  /// Whether "sym" is "self" in its own type's "drop", whose end
  /// drops what is left of it field by field.
  static auto IsSelfInItsOwnDrop(
    VariableSymbol const &sym, TypeRef const &ref, ScopeManager &sm, CompilerMetaData &meta) -> bool;

  /// The parts "moves" took from inside the place "prefix" leads to
  /// (an empty one: the whole value), each as the field names walked
  /// from there.
  static auto MovedPathsUnder(
    Vec<regions::PlaceAt> const &moves, Vec<regions::PlaceStep> const &prefix)
    -> Vec<Vec<spp::utils::InternedId>>;

  /// An ICE for a recorded move through a method's result (an opaque
  /// step), which no program reaches: see "MovedPathsUnder".
  static auto RaiseIfThroughCall(regions::PlaceAt const &move) -> void;

  /// "NeedsDrop", past the types in "seen".
  static auto NeedsDropImpl(
    TypeRef const &type, Set<TypeSymbol const*> &seen, ScopeManager &sm,
    CompilerMetaData &meta) -> bool;

  /// Whether "proto" is a destructor, of a type superimposing "Drop":
  /// a "drop" with a body, taking "self" by value and nothing else. A
  /// class is free to have other methods of that name.
  static auto IsDestructor(
    FunctionPrototypeAst const &proto) -> bool;

  /// Find an overload for a types destructor, rather than
  /// just the prototype; instantiating it needs the block
  /// that declares it and the arguments that block was bound
  /// with too.
  static auto FindDropOverloadInfo(
    TypeSymbol const &type_sym, ScopeManager &sm,
    CompilerMetaData &meta) -> FnOverload;

  /// The prototype a destructor call is actually made against,
  /// which for a destructor declared in a generic "sup" block
  /// is the instantiation for that block's arguments rather
  /// than the template. The lookup and the minting are driven
  /// from the same scope (the type symbol's), so that both
  /// normalise the arguments identically.
  static auto DropProtoFor(
    TypeSymbol const &type_sym, ScopeManager &sm, CompilerMetaData &meta,
    const bool instantiate, asts::Site at = {}) -> FunctionPrototypeAst*;
}

auto spp::analyse::utils::drop_utils::FindDropOverloadInfo(
  TypeSymbol const &type_sym, ScopeManager &sm,
  CompilerMetaData &meta) -> FnOverload {

  // No overload: every field null.
  const auto none = [] { return FnOverload(); };

  // A bound generic parameter stands for its argument, and it
  // is the argument that has the methods.
  if (const auto bound = type_sym.AsBound(); bound != &type_sym) {
    return FindDropOverloadInfo(*bound, sm, meta);
  }

  // A generic that was never bound, or a symbol with no
  // scope of its own, has no attributes and no methods
  // to find. Todo: What if we constrain generic with Drop?
  if (type_sym.LinkedScope == nullptr) { return none(); }

  // The type only has a destructor if it superimposes
  // "Drop". This is checked before looking for the method,
  // because a class is free to declare a method called
  // "drop" without meaning this at all.
  const auto superimposes_drop = genex::any_of(
    type_sym.LinkedScope->GetSupScopes(), [&](auto const *sup_scope) {
      if (sup_scope->LinkedTypeSymbol == nullptr) { return false; }
      return marker_sups::IsDropMarker(TypeRef::ForKindCheck(*sup_scope), *sup_scope);
    });
  if (not superimposes_drop) { return none(); }

  // Find the "drop" the type actually inherits.
  // "GetAllFnScopes" searches the sup scopes,
  // so an override on the type itself and an
  // implementation inherited from a type it extends
  // are both found here.
  const auto drop_name = IdentifierAst(0, "drop");
  auto overloads = overload_resolution::GetAllFnScopes(
    drop_name, FromPtr(type_sym.LinkedScope), sm, meta);

  // "FunMov::drop" frees a closure's environment, which a functor (a
  // class extending a function type) does not have.
  static const auto closure_drop = spp::utils::Intern("std.function.FunMov.drop");
  const auto is_functor = fn_values::IsFunctor(TypeRef::ForKindCheck(type_sym, *type_sym.LinkedScope), *type_sym.LinkedScope);
  for (auto &overload : overloads) {
    if (is_functor and overload.Proto->IntrinsicName == closure_drop) { continue; }
    if (IsDestructor(*overload.Proto)) { return std::move(overload); }
  }

  return none();
}

auto spp::analyse::utils::drop_utils::IsDestructor(
  FunctionPrototypeAst const &proto) -> bool {
  // "Drop::drop" itself is abstract with an empty body:
  // a type that superimposes "Drop" but never overrides
  // "drop" resolves to it, and calling it would be a call
  // into nothing.
  if (proto.Name->Val != "drop" or proto.AbstractAnnotation != nullptr) { return false; }

  // Destroying a value consumes it, so the destructor is
  // the "self" overload taking nothing else. Anything with
  // a borrow convention, or with other parameters, is an
  // unrelated method that happens to share the name.
  auto const *const self_param = proto.FnParamGroup->GetSelfParam();
  return self_param != nullptr and self_param->Conv == nullptr
    and proto.FnParamGroup->GetNonSelfParams().empty();
}

auto spp::analyse::utils::drop_utils::DropProtoFor(
  TypeSymbol const &type_sym, ScopeManager &sm, CompilerMetaData &meta,
  const bool instantiate, const asts::Site at) -> FunctionPrototypeAst* {
  // Get the type symbol and find the drop overload. A nullptr
  // overload means that std::mem::ops::drop will be used (ie
  // consume all and drop in reverse attribute order). Todo
  // verify this about nullptr overload proto retrieved.
  auto const &sym = *type_sym.AsBound();
  const auto overload = FindDropOverloadInfo(sym, sm, meta);
  if (overload.Proto == nullptr or sym.LinkedScope == nullptr) { return overload.Proto; }

  // Either just find the overload or instantiate it too (this
  // will only instantiate it if it hasn't already been).
  auto tm = sm.NewManagerAt(FromPtr(sym.LinkedScope));

  // The generics the drop's block binds, keyed as its instance is filed: by parameter, and with none bound, as the
  // empty key an instantiation over no arguments is filed under ("Scope::ArgsIdOf").
  auto bound = scopes::GenericSubst();
  if (overload.ReachedThrough != nullptr) {
    for (auto const &gn : overload.ReachedThrough->BoundGns()) {
      if (gn.ParamId != 0) { bound.Bind(gn.ParamId, gn.Value); }
    }
  }
  const auto bound_id = scopes::ArgsIdOfBindings(bound, *tm.CurrentScope);
  const auto args_id = bound_id != nullptr ? bound_id : scopes::InternTypeKey(scopes::TypeKey());
  return instantiate
    ? monomorphization::RequireFnInstance(*overload.Proto, *overload.FnScope, args_id, Nullopt, tm, meta, at)
    : monomorphization::FindRequiredFnInstance(*overload.Proto, args_id);
}

auto spp::analyse::utils::drop_utils::FindDropOverload(
  TypeSymbol const &type_sym, ScopeManager &sm,
  CompilerMetaData &meta) -> FunctionPrototypeAst* {
  // Wrap the implementation, specifying no instantiation.
  return DropProtoFor(type_sym, sm, meta, false);
}

auto spp::analyse::utils::drop_utils::EndsArgument(
  FunctionPrototypeAst const &proto, FunctionCallArgumentAst const &arg, const bool is_receiver,
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  // Only a value given as it is can be ended, not a borrow of one.
  if (arg.Conv != nullptr) { return false; }
  static const auto drop_name = spp::utils::Intern("std.mem.ops.drop");
  if (proto.IntrinsicName == drop_name) { return true; }
  if (not is_receiver) { return false; }
  const auto receiver = arg.Val->InferTypeRef(sm, meta);
  if (receiver.Symbol == nullptr or receiver.IsBorrowed()) { return false; }
  const auto own_drop = FindDropOverload(*receiver.Symbol, sm, meta);
  return own_drop != nullptr and (own_drop == &proto
    or (own_drop->BuiltinAnnotation != nullptr and own_drop->BuiltinAnnotation == proto.BuiltinAnnotation));
}

auto spp::analyse::utils::drop_utils::NeedsDrop(
  TypeRef const &type, ScopeManager &sm,
  CompilerMetaData &meta) -> bool {
  auto seen = Set<TypeSymbol const*>();
  return NeedsDropImpl(type, seen, sm, meta);
}

auto spp::analyse::utils::drop_utils::NeedsDropImpl(
  TypeRef const &type, Set<TypeSymbol const*> &seen, ScopeManager &sm,
  CompilerMetaData &meta) -> bool {
  using type_members::GetAllParts;
  using type_predicates::IsTypeGenerator;

  // A borrow does not own what it points at, so nothing
  // behind it is this scope's to destroy.
  if (type.Symbol == nullptr or type.IsBorrowed()) { return false; }

  // Everything below - copyability, the sup chain, the
  // attributes - is a property of the type actually being
  // destroyed rather than of the name it arrived under,
  // so a bound parameter is read through first. An unbound
  // parameter has no linked scope, and nothing to drop.
  auto const &type_sym = *type.Symbol->AsBound();
  if (type_sym.LinkedScope == nullptr) { return false; }

  // Generators are managed by the handle's owner (special
  // management).
  if (IsTypeGenerator(type, *sm.CurrentScope)) { return true; }

  // A copyable value does not need dropping because it
  // can't ever be moved, so "dropping" it is meaningless.
  if (type_sym.IsCopyable()) { return false; }

  // One seen already needs no drop, or the search had ended.
  // An editor's compile goes on past a class that holds itself
  // (E15), so it can come round again.
  if (not seen.insert(&type_sym).second) { return false; }

  // A destructor of its own settles it without having to
  // look at the attributes at all
  if (FindDropOverloadInfo(type_sym, sm, meta).Proto != nullptr) { return true; }

  // A variant holds one of its members at a time, behind a
  // tag rather than as parts: it is worth dropping if any
  // member it can hold is.
  if (type_predicates::IsTypeVariant(type, *sm.CurrentScope)) {
    return genex::any_of(
      type_members::VariantMemberRefs(type, *sm.CurrentScope), [&](auto const &member) {
        return NeedsDropImpl(member, seen, sm, meta);
      });
  }

  // Otherwise the type is only worth dropping if something
  // it holds is, each part read where it was found.
  return genex::any_of(
    GetAllParts(type, *sm.CurrentScope, true), [&](auto const &part) {
      return NeedsDropImpl(part.Ref, seen, sm, meta);
    });
}

auto spp::analyse::utils::drop_utils::EnsureDropInstantiated(
  TypeRef const &type, ScopeManager &sm, CompilerMetaData &meta,
  Vec<Vec<spp::utils::InternedId>> const &taken_apart, const asts::Site at) -> void {
  //
  auto seen = Set<TypeSymbol const*>();

  // Todo: can we use c++23/26 explicit "self" here?
  // MSVC does not see block-scope using-declarations from inside
  // this generic lambda, so the calls below are qualified.
  const auto walk = [&](auto const &self, TypeRef const &ref) -> void {
    // A bound generic parameter stands for its argument, so
    // everything below is a property of the type actually being
    // destroyed rather than of the name it arrived under.
    if (ref.Symbol == nullptr or ref.IsBorrowed()) { return; }
    auto const &sym = *ref.Symbol->AsBound();
    if (sym.LinkedScope == nullptr) { return; }
    if (not seen.insert(&sym).second) { return; }

    // A generator is destroyed by "llvm.coro.destroy", which
    // calls nothing of ours, and anything that destroys to
    // nothing needs nothing minted for it.
    if (type_predicates::IsTypeGenerator(ref, *sm.CurrentScope)) { return; }
    if (not NeedsDrop(ref, sm, meta)) { return; }

    // A destructor of its own is the whole of this type's
    // destruction: "EmitDrop" calls it and does not go on to the
    // attributes, because the destructor is what answers for them.
    if (DropProtoFor(sym, sm, meta, true, at) != nullptr) { return; }

    // A variant is destroyed as whichever member it holds, so
    // every member's destructor has to exist.
    if (type_predicates::IsTypeVariant(ref, *sm.CurrentScope)) {
      for (auto const &member : type_members::VariantMemberRefs(ref, *sm.CurrentScope)) { self(self, member); }
      return;
    }

    // Otherwise destruction is part by part, and it is their
    // destructors that have to exist.
    for (auto const &part : type_members::GetAllParts(ref, *sm.CurrentScope, true)) {
      if (part.Ref.Symbol == &sym) { continue; }
      self(self, part.Ref);
    }
  };

  // Recursive drop search. A place taken apart is destroyed part by
  // part, its own destructor not run, and one with a part taken apart
  // inside it is reached part by part too: so wherever a taken-apart
  // path leads, its parts (a variant's members, through the member a
  // path names: "type_members::VariantMemberStep") are searched as
  // well as the place's own destructor. One instantiated and not used
  // costs nothing; one used and not instantiated destroys field by
  // field.
  const auto apart = [&](auto const &self, TypeRef const &ref, Vec<spp::utils::InternedId> &path) -> void {
    walk(walk, ref);
    const auto under = genex::any_of(taken_apart, [&](auto const &taken) { return StartsWith(taken, path); });
    if (not under) { return; }
    seen.clear();
    for (auto const &member : type_members::VariantMemberRefs(ref, *sm.CurrentScope)) {
      path.emplace_back(type_members::VariantMemberStep(member));
      self(self, member, path);
      path.pop_back();
    }
    for (auto const &part : type_members::GetAllParts(ref, *sm.CurrentScope)) {
      path.emplace_back(part.Step->NameId());
      self(self, part.Ref, path);
      path.pop_back();
    }
  };
  auto path = Vec<spp::utils::InternedId>();
  apart(apart, type, path);
}

auto spp::analyse::utils::drop_utils::CheckDestructorStillReachable(
  VariableSymbol const &sym, memory_state::MemoryState const &state, const asts::Site exit_point,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Nothing taken out of it is nothing to put back.
  const auto gone = PartsGone(state);
  if (gone.empty()) { return; }
  if (sym.Type == nullptr) { Ice(exit_point, *sm.CurrentScope, "partly moved variable has no type"); }

  // A borrow does not own what it points at, so the value
  // behind it is not this scope's to destroy.
  if (sym.IsBorrow()) { return; }

  RaiseIfGoneStrands(
    sym.TypeRefIn(*sm.CurrentScope), gone, {}, TakenApartPathsUnder(state.TakenApart, {}), exit_point, sm, meta);
}

auto spp::analyse::utils::drop_utils::RaiseIfGoneStrands(
  TypeRef const &root, Vec<regions::PlaceAt> const &gone, Vec<regions::PlaceStep> const &prefix,
  Vec<Vec<spp::utils::InternedId>> const &taken_apart, const asts::Site exit_point,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  for (auto const &move : gone) {
    auto const &steps = move.Of->Steps;
    if (steps.size() <= prefix.size() or not StartsWith(steps, prefix)) { continue; }
    const auto rel = Vec<regions::PlaceStep>(steps.begin() + static_cast<std::ptrdiff_t>(prefix.size()), steps.end());
    RaiseIfPathStrandsDestructor(root, rel, move.Site, exit_point, sm, meta, taken_apart);
  }
}

auto spp::analyse::utils::drop_utils::PartsGone(
  memory_state::MemoryState const &state) -> Vec<regions::PlaceAt> {
  auto gone = state.PartialMoves;
  for (auto const &maybe : state.MaybePartialMoves) { gone.emplace_back(maybe.Part); }
  return gone;
}

auto spp::analyse::utils::drop_utils::TakenApartPathsUnder(
  Vec<regions::PlaceAt> const &taken_apart, Vec<regions::PlaceStep> const &prefix)
  -> Vec<Vec<spp::utils::InternedId>> {
  auto paths = Vec<Vec<spp::utils::InternedId>>();
  for (auto const &place : taken_apart) {
    auto const &steps = place.Of->Steps;
    if (not StartsWith(steps, prefix)) { continue; }
    auto &path = paths.emplace_back();
    for (auto i = prefix.size(); i < steps.size(); ++i) { path.emplace_back(steps[i].Name); }
  }
  return paths;
}

auto spp::analyse::utils::drop_utils::RaiseIfPathStrandsDestructor(
  TypeRef const &root, Vec<regions::PlaceStep> const &steps, const asts::Site move,
  const asts::Site exit_point, ScopeManager &sm, CompilerMetaData &meta,
  Vec<Vec<spp::utils::InternedId>> const &taken_apart) -> void {
  // Each value the path reaches *through* is asked in turn: the root first, then one step further in for each name
  // the path passes on its way. The place it lands on is not one of them - taking a whole field out hands that
  // field's destructor to whoever received it, and only taking something from inside a value strands the value's
  // own. That is what stops the last step being walked, and what makes "let x = o.inner" fine where
  // "let x = o.inner.val" is not.
  for (auto i = 0uz; i < steps.size(); ++i) {
    const auto [part_ref, part_scope] = regions::DescendToPart(root, *sm.CurrentScope, steps, i);
    if (part_ref.Symbol == nullptr or part_scope == nullptr) { break; }
    const auto apart = genex::any_of(taken_apart, [&](auto const &path) {
      return path.size() == i and std::equal(path.begin(), path.end(), steps.begin(), [](auto id, auto const &step) {
        return id == step.Name;
      });
    });
    if (apart) { continue; }
    const auto destructor = FindDropOverload(*part_ref.Symbol, sm, meta);
    if (destructor == nullptr) { continue; }

    // Held in a local so the view handed to the error outlives it.
    const auto owner_name = part_ref.Symbol->FqName()->WithoutGns()->ToString();
    Raise<errors::SppPartialMoveOfDestructibleValueError>(
      ERR_ARGS(exit_point, move, *destructor->Name, StrView(owner_name)));
  }
}

auto spp::analyse::utils::drop_utils::IsOwnedIn(
  VariableSymbol const &sym, memory_state::MemoryState const &state, ScopeManager const &sm) -> bool {
  // Only a local owns a value it has to answer for. A generic or a constant has no runtime existence, and a
  // flow-narrowing symbol is a view of another symbol's value (which owns it). A "$" temporary a desugaring made is a
  // local like any other. So is a capture taken by value, in the closure's body: such a closure is a "FunMov", so a
  // call consumes it, and its body owns what it captured as a function's owns its parameters, dropping what it did
  // not move out (the caller then only frees the environment). A borrowed capture owns nothing ("IsBorrow" below).
  if (sym.Kind != VariableKind::Local and sym.Kind != VariableKind::Temporary and sym.Kind != VariableKind::Capture) {
    return false;
  }

  // A closed pack holds nothing itself: its elements are parameters of their own, each answering for its value.
  // An open one holds what its elements are: nothing owned when each is copied ("..xs: S32", "..xs: Ts" with
  // "Ts: Copy"), whatever its tuple of unknown length says.
  if (sym.Pack.has_value() and not sym.Pack->Open) { return false; }
  if (sym.Pack.has_value()) {
    const auto element = sm.CurrentScope->FindTypeSymbol(
      FromPtr(sym.Pack->Element->WithoutConvention().get()));
    if (element != nullptr and element->IsCopyable()) { return false; }
  }
  if (sym.Type == nullptr or sym.MemInfo == nullptr) {
    Ice(*sym.Name, *sm.CurrentScope, "local variable has no type");
  }

  // A borrow points at a value that belongs to someone else; a copyable value is never owned by one place, as
  // copying leaves the original in place; and a "!" value never exists, the code binding it cannot finish.
  if (sym.IsBorrow()) { return false; }
  const auto type = sym.TypeRefIn(*sm.CurrentScope);
  if (not type.IsMoveOnly()) { return false; }


  // Taken on some of the paths that met and not on others, whole or in part: a path that did not take a part
  // still owns it. The witnesses kept are the first path's, so the value can read as taken while another path
  // still owns it.
  const auto owned_on_some_path = state.MaybeInit.has_value() or not state.MaybePartialMoves.empty();

  // The value already left, whole.
  if (state.AstInitialization == nullptr and not owned_on_some_path) { return false; }

  // A holder of loans (a "&mut"-capturing closure, a borrowing generator or future) is owned like any other value:
  // it owns its environment or frame. It cannot be moved away, but a drop ends it and its loans together.

  // Taking every non-copyable part off a value leaves nothing to own. A destructure is the usual way that happens,
  // and a case pattern's destructure only ever records the parts it bound, never the value itself, so the parts are
  // all there is to go on.
  if (state.PartialMoves.empty() or owned_on_some_path) { return true; }
  return not regions::RegionConsumed(
    regions::Place{.Root = const_cast<VariableSymbol*>(&sym), .Steps = {}}, type, *sm.CurrentScope,
    state.PartialMoves);
}

auto spp::analyse::utils::drop_utils::OwnedOnPath(
  VariableSymbol const &sym, memory_state::MemoryState const &state, Scope const &owner_scope,
  const asts::Site at, ScopeManager &sm, CompilerMetaData &meta) -> Opt<OwnedValue> {
  if (not IsOwnedIn(sym, state, sm)) { return Nullopt; }

  // Held on only some of the paths that met before this one: each path that still held it dropped it before they met,
  // the whole of it, or a part ("OwnedOnJoinPath"), which is then gone on every path.
  if (state.MaybeInit.has_value()) { return Nullopt; }
  auto moved = MovedPathsUnder(PartsGone(state), {});

  // What a destructure took apart is dropped field by field, its type's own "drop" not run, and so is "self" left at
  // the end of its own type's "drop" (running that "drop" again would recurse): a part moved out of either strands
  // nothing. Any other value's own "drop" cannot be run on what is left of it with a part missing (E106).
  const auto ref = sym.TypeRefIn(owner_scope);
  auto taken_apart = TakenApartPathsUnder(state.TakenApart, {});
  if (IsSelfInItsOwnDrop(sym, ref, sm, meta)) { taken_apart.emplace_back(); }
  else { CheckDestructorStillReachable(sym, state, at, sm, meta); }

  // Nothing written calls this drop, so its destructor may never have been instantiated, and destroying it without
  // one would go field by field: a "Vec" frees its buffer without dropping the elements in it.
  EnsureDropInstantiated(ref, sm, meta, taken_apart, at);
  return OwnedValue{
    .Name = sym.Name, .Moved = std::move(moved), .DeclaredAt = sym.Name->PosStart(),
    .TakenApart = std::move(taken_apart)};
}

auto spp::analyse::utils::drop_utils::EndRegion(
  Scope const &scope, const asts::Site at, ScopeManager &sm,
  CompilerMetaData &meta) -> Vec<OwnedValue> {
  auto owned = Vec<OwnedValue>();
  for (auto *const sym : scope.GetOwners()) {
    // A part taken from inside a value with its own "drop" strands it (E106), even when the part was all it owned:
    // only a whole destructure in the type's own methods takes such a value apart. "OwnedOnPath" checks a value still
    // owned.
    auto const &state = memory_state::StateOf(*sm.CurrentScope, *sym);
    if (auto value = OwnedOnPath(*sym, state, scope, at, sm, meta)) { owned.emplace_back(std::move(*value)); }
    else if (sym->Type != nullptr and not IsSelfInItsOwnDrop(*sym, sym->TypeRefIn(scope), sm, meta)) {
      CheckDestructorStillReachable(*sym, state, at, sm, meta);
    }
  }
  SortNewestFirst(owned);
  return owned;
}

auto spp::analyse::utils::drop_utils::SortNewestFirst(
  Vec<OwnedValue> &owned) -> void {
  // As a type drops its fields: by where each is declared, a table having no order of its own.
  genex::actions::sort(owned, std::greater{}, [](auto const &value) { return value.DeclaredAt.value_or(0uz); });
}

auto spp::analyse::utils::drop_utils::OwnersAround(
  Scope const &scope, CompilerMetaData const &meta) -> Map<VariableSymbol const*, Scope const*> {
  auto owners = Map<VariableSymbol const*, Scope const*>();
  if (meta.EnclosingFnScope == nullptr or &scope == meta.EnclosingFnScope) { return owners; }
  for (auto const *s = scope.Parent; s != nullptr; s = s->Parent) {
    for (auto *const sym : s->GetOwners()) { owners.emplace(sym, s); }
    if (s == meta.EnclosingFnScope) { break; }
  }
  return owners;
}

auto spp::analyse::utils::drop_utils::OwnedOnJoinPath(
  VariableSymbol const &sym, memory_state::MemoryState const &joined, memory_state::MemoryState const &path,
  Map<VariableSymbol const*, Scope const*> const &owners, const asts::Site at,
  ScopeManager &sm, CompilerMetaData &meta) -> Opt<OwnedValue> {
  if (not joined.MaybeInit.has_value() and joined.MaybePartialMoves.empty()) { return Nullopt; }
  const auto owner = owners.find(&sym);
  if (owner == owners.end()) { return Nullopt; }
  if (joined.MaybeInit.has_value()) { return OwnedOnPath(sym, path, *owner->second, at, sm, meta); }

  // The paths disagree only about parts: this path drops those of them it still holds, and nothing else, so what they
  // agree it holds is still held after the join (it is the value less those parts: everything outside them counts as
  // moved here, "PathsOutside").
  auto drops = Vec<Vec<spp::utils::InternedId>>();
  for (auto const &[part, _] : joined.MaybePartialMoves) {
    const auto gone_here = genex::any_of(path.PartialMoves, [&](auto const &move) {
      return regions::Relate(*move.Of, *part.Of) == regions::MemRegionRelation::Contains;
    }) or genex::any_of(path.MaybePartialMoves, [&](auto const &maybe) { return *maybe.Part.Of == *part.Of; });
    if (gone_here) { continue; }
    drops.append_range(MovedPathsUnder({part}, {}));
  }
  if (drops.empty()) { return Nullopt; }
  auto value = OwnedOnPath(sym, path, *owner->second, at, sm, meta);
  if (value.has_value()) {
    value->Moved.append_range(PathsOutside(sym.TypeRefIn(*owner->second), *owner->second, drops));
  }
  return value;
}

auto spp::analyse::utils::drop_utils::PathsOutside(
  TypeRef const &root, Scope const &scope, Vec<Vec<spp::utils::InternedId>> const &keep)
  -> Vec<Vec<spp::utils::InternedId>> {
  auto outside = Vec<Vec<spp::utils::InternedId>>();
  auto path = Vec<spp::utils::InternedId>();
  const auto walk = [&](auto const &self, TypeRef const &ref) -> void {
    auto children = Vec<Pair<spp::utils::InternedId, TypeRef>>();
    for (auto const &member : type_members::VariantMemberRefs(ref, scope)) {
      children.emplace_back(type_members::VariantMemberStep(member), member);
    }
    if (children.empty()) {
      for (auto const &part : type_members::GetAllParts(ref, scope)) {
        children.emplace_back(part.Step->NameId(), part.Ref);
      }
    }
    for (auto const &[step, child] : children) {
      path.emplace_back(step);
      if (genex::any_of(keep, [&](auto const &kept) { return kept == path; })) {}
      else if (genex::any_of(keep, [&](auto const &kept) { return StartsWith(kept, path); })) { self(self, child); }
      else { outside.emplace_back(path); }
      path.pop_back();
    }
  };
  if (genex::none_of(keep, [](auto const &kept) { return kept.empty(); })) { walk(walk, root); }
  return outside;
}

auto spp::analyse::utils::drop_utils::ReleaseOwnedLoans(
  Scope const &scope) -> void {
  // What matters is where the holder was declared, not where
  // the borrow was made: a handle declared further out carries
  // its borrow on past this scope.
  auto &loans = memory_state::LoansOf(scope);
  for (auto const *const sym : scope.GetOwners()) { loan_utils::ReleaseLoans(loans, *sym); }
}

auto spp::analyse::utils::drop_utils::AddDrops(
  Vec<OwnedValue> &into, Vec<OwnedValue> drops) -> void {
  if (drops.empty()) { return; }
  into.append_range(std::move(drops));
  SortNewestFirst(into);
}

auto spp::analyse::utils::drop_utils::JoinPaths(
  Vec<VariableSymbol*> const &syms, Vec<JoinPath> const &paths,
  Map<VariableSymbol const*, Scope const*> const &owners, ScopeManager &sm, CompilerMetaData &meta,
  Opt<JoinPath> const &carried) -> Vec<Vec<OwnedValue>> {
  auto drops = Vec<Vec<OwnedValue>>(paths.size());
  for (auto *const sym : syms) {
    const auto state_on = [&](JoinPath const &path) { return StateOnPath(path, *sym, *sm.CurrentScope); };
    auto on_paths = paths | genex::views::transform(state_on) | genex::to<Vec>();
    auto states = Vec<Pair<memory_state::MemoryState, asts::Site>>();
    if (carried.has_value()) { states.emplace_back(state_on(*carried), carried->At); }
    for (auto i = 0uz; i < paths.size(); ++i) { states.emplace_back(on_paths[i], paths[i].At); }
    auto joined = memory_state::JoinAll(std::move(states), *sym, *sm.CurrentScope);
    for (auto i = 0uz; i < paths.size(); ++i) {
      if (auto value = OwnedOnJoinPath(*sym, joined, on_paths[i], owners, paths[i].End, sm, meta)) {
        drops[i].emplace_back(std::move(*value));
      }
    }
    memory_state::StateOf(*sm.CurrentScope, *sym) = std::move(joined);
  }
  for (auto &path_drops : drops) { SortNewestFirst(path_drops); }
  return drops;
}

auto spp::analyse::utils::drop_utils::StateOnPath(
  JoinPath const &path, VariableSymbol const &sym, Scope const &scope) -> memory_state::MemoryState {
  return path.State == nullptr ? memory_state::StateOf(scope, sym) : memory_state::StateIn(*path.State, sym);
}

auto spp::analyse::utils::drop_utils::JoinedPathLoans(
  Vec<JoinPath> const &paths, Scope const &scope, Opt<loan_utils::LoanSet const&> carried, const asts::Site carried_at)
  -> loan_utils::LoanSet {
  auto const &now = memory_state::LoansOf(scope);
  const auto loans_on = [&](JoinPath const &path) -> loan_utils::LoanSet const& {
    return path.State == nullptr ? now : path.State->Loans;
  };
  auto joined = carried.has_value() ? *carried : loans_on(paths.front());
  const auto first_at = carried.has_value() ? carried_at : paths.front().At;
  for (auto i = carried.has_value() ? 0uz : 1uz; i < paths.size(); ++i) {
    loan_utils::JoinLoans(joined, loans_on(paths[i]), first_at, paths[i].At);
  }
  return joined;
}

auto spp::analyse::utils::drop_utils::DropOnEveryPath(
  VariableSymbol const &sym, Scope const &owner_scope, Vec<JoinPath> const &paths,
  Vec<Vec<OwnedValue>> &drops, ScopeManager &sm, CompilerMetaData &meta) -> void {
  for (auto i = 0uz; i < paths.size(); ++i) {
    if (auto value = OwnedOnPath(sym, StateOnPath(paths[i], sym, *sm.CurrentScope), owner_scope, paths[i].End, sm, meta)) {
      drops[i].emplace_back(std::move(*value));
    }
  }
}

SPP_MOD_BEGIN
spp::analyse::utils::drop_utils::TemporaryRegion::TemporaryRegion(
  Scope const &scope) :
  _Scope(&scope),
  _From(scope.Declarations.size()) {
}

auto spp::analyse::utils::drop_utils::TemporaryRegion::Whole(
  Scope const &scope) -> TemporaryRegion {
  auto region = TemporaryRegion(scope);
  region._From = 0;
  return region;
}

auto spp::analyse::utils::drop_utils::TemporaryRegion::Declared() const -> Vec<VariableSymbol*> {
  auto declared = Vec<VariableSymbol*>();
  for (auto *const sym : _Scope->Declarations | genex::views::drop(_From)) {
    if (sym->Kind == VariableKind::Temporary and not genex::contains(declared, sym)) { declared.emplace_back(sym); }
  }
  return declared;
}

auto spp::analyse::utils::drop_utils::TemporaryRegion::End(
  const asts::Site end, ScopeManager &sm, CompilerMetaData &meta, Opt<IdentifierAst const&> own_let) const
  -> Vec<OwnedValue> {
  auto owned = Vec<OwnedValue>();
  const auto declared = Declared();
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  // A temporary still borrowed from past the region lives on, to its scope's end: a "GenOnce" frame whose yield is
  // held ("let x = v[i]"), and one a kept temporary borrows from (the forward's frame "v[i]" reads through, whose view
  // it points into).
  auto kept = Vec<VariableSymbol*>();
  for (auto grew = not loans.empty(); grew;) {
    grew = false;
    for (auto *const sym : declared) {
      if (genex::contains(kept, sym)) { continue; }
      const auto borrowed_on = genex::any_of(loans, [&](auto const &loan) {
        return loan_utils::RootOf(loan) == sym
          and (genex::contains(kept, loan.Holder) or not genex::contains(declared, loan.Holder));
      });
      if (borrowed_on) { kept.emplace_back(sym); grew = true; }
    }
  }

  for (auto *const sym : declared) {
    if (own_let.has_value() and sym->Name->NameId() == own_let->NameId()) { continue; }
    if (genex::contains(kept, sym)) { continue; }

    // Ended here, it holds nothing on ("ReleaseOwnedLoans", at a scope's end).
    loan_utils::ReleaseLoans(loans, *sym);

    // Dropped here, the temporary is gone: the scope's end does not
    // drop it again (one a destructure took apart is still owned).
    auto &state = memory_state::StateOf(*sm.CurrentScope, *sym);
    if (auto value = OwnedOnPath(*sym, state, *_Scope, end, sm, meta)) {
      owned.emplace_back(std::move(*value));
      state.MovedBy(end);
    }
  }
  SortNewestFirst(owned);
  return owned;
}

auto spp::analyse::utils::drop_utils::TemporaryRegion::Held(
  const asts::Site end, ScopeManager &sm, CompilerMetaData &meta, Vec<VariableSymbol*> const &except) const
  -> Vec<OwnedValue> {
  auto owned = Vec<OwnedValue>();
  for (auto *const sym : Declared()) {
    if (genex::contains(except, sym)) { continue; }
    if (auto value = OwnedOnPath(*sym, memory_state::StateOf(*sm.CurrentScope, *sym), *_Scope, end, sm, meta)) {
      owned.emplace_back(std::move(*value));
    }
  }
  SortNewestFirst(owned);
  return owned;
}
SPP_MOD_END

auto spp::analyse::utils::drop_utils::ForgetIterationBindings(
  Scope const &loop_scope) -> void {
  // A state no longer in the flow is read from the symbol again,
  // as analysis left it: as the first iteration reads it.
  auto *const flow = memory_state::FlowOf(loop_scope);
  if (flow == nullptr) { return; }
  for (auto const &sym : loop_scope.LetBindings) { flow->States.erase(sym.get()); }
}

auto spp::analyse::utils::drop_utils::OwnedUpToFn(
  const asts::Site exit_point,
  ScopeManager &sm, CompilerMetaData &meta) -> OwnedScopes {
  // Outside a function there is nothing to drop: a module-level
  // constant outlives every scope that reads it. Every scope out
  // to the function's is left: an exit out of more loops than
  // there are.
  if (meta.EnclosingFnScope == nullptr) { return {}; }
  auto iteration = Vec<OwnedValue>();
  return OwnedUpToLoop(exit_point, std::numeric_limits<std::size_t>::max(), false, sm, meta, iteration);
}

auto spp::analyse::utils::drop_utils::OwnedAtSuspend(
  const asts::Site suspend_point, ScopeManager &sm,
  CompilerMetaData &meta) -> OwnedScopes {
  // Destroying the frame ends every borrow there is: what holds one in the frame goes with it, and the caller gave up
  // whatever was lent out to it (a yield) before the frame could be destroyed. Otherwise it leaves every scope out to
  // the coroutine's as a "ret" would, with the loans put back afterwards: the path goes on past the suspension
  // untouched.
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto saved_loans = std::move(loans);
  loans.clear();
  auto owned = OwnedUpToFn(suspend_point, sm, meta);
  loans = std::move(saved_loans);
  return owned;
}

auto spp::analyse::utils::drop_utils::OwnedUpToLoop(
  const asts::Site exit_point, const std::size_t num_exits,
  const bool has_skip, ScopeManager &sm, CompilerMetaData &meta,
  Vec<OwnedValue> &iteration) -> OwnedScopes {
  // A value still being built inside the loops left is not made on this path:
  // what it holds is dropped by the edge.
  auto const &flow = *memory_state::FlowOf(*sm.CurrentScope);
  const auto left = has_skip ? num_exits + 1 : num_exits;
  const auto first = left > flow.Loops.size() ? 0uz : flow.Loops[flow.Loops.size() - left].FirstBuild;
  for (auto const &part : flow.InBuilds | genex::views::drop(first)) {
    EnsureDropInstantiated(*part.Type, sm, meta, {}, *part.Value);
    meta.Facts->HeldParts.Set(*part.Value, *part.Type);
  }

  // Read only: the memory check walks statements in order rather than
  // following branches, so the walk on past this statement must
  // find the state as it was.
  auto loops_seen = 0uz;
  auto owned = OwnedScopes();

  for (auto const *scope = sm.CurrentScope; scope != nullptr; scope = scope->Parent) {
    // An iterable loop is rewritten into a conditional one
    // before this stage, so matching the conditional form
    // covers both.
    const auto is_loop = scope->AstNode != nullptr
      and asts::AstAs<LoopConditionalExpressionAst>(scope->AstNode) != nullptr;

    if (is_loop) {
      // The loop after the ones being exited is the one a
      // trailing "skip" continues, so its own scope survives
      // this statement, but the iteration it is in ends.
      loops_seen += 1;
      if (loops_seen > num_exits) {
        if (has_skip) { iteration = TemporaryRegion::Whole(*scope).Held(exit_point, sm, meta, {}); }
        break;
      }
    }

    owned.emplace_back(EndRegion(*scope, exit_point, sm, meta));
    if (is_loop and loops_seen == num_exits and not has_skip) { break; }
    if (scope == meta.EnclosingFnScope) { break; }
  }
  return owned;
}

auto spp::analyse::utils::drop_utils::OwnedBeforeWrite(
  Opt<VariableSymbol const&> sym, ExpressionAst &target, ScopeManager &sm,
  CompilerMetaData &meta) -> Opt<OwnedValue> {
  // If the type ref is not "move only", it is never dropped. This covers "Copy"
  // extended values, borrows, "!" types etc..
  const auto ref = target.InferTypeRef(sm, meta).WithoutConvention();
  if (not ref.IsMoveOnly()) { return Nullopt; }

  // An abstract type ("Self" in a default method: "self@ = source.clone()" in
  // "Clone::clone_from") says nothing about what is dropped until a class is
  // chosen; don't do anything until we are handling a concrete version.
  const auto ref_scope = ref.Symbol->LinkedScope;
  if (ref_scope != nullptr and not type_members::GetUnimplementedAbstractMethods(*ref_scope).empty()) {
    return Nullopt;
  }

  // A view ("o" narrowed by a "case", an "is" binding) owns nothing: what is
  // written over through it is its root's, and so are the moves out of it.
  while (sym.has_value() and regions::IsView(*sym)) { sym = FromPtr(sym->ViewRoot); }

  // Through a borrow ("self.a = .." with "&mut self", "x@ = .."), the value
  // written over belongs to whoever is borrowed from, and nothing can have been
  // taken out of it: it is there, whole.
  if (not sym.has_value() or sym->IsBorrow()) {
    EnsureDropInstantiated(ref, sm, meta, {}, target);
    return OwnedValue{};
  }

  // Nullopt is returned for a non-local variable, a non-initialised variable,
  // and a non-place variable
  auto const &state = memory_state::StateOf(*sm.CurrentScope, *sym);
  if (sym->Kind != scopes::VariableKind::Local
    or state.AstInitialization == nullptr) { return Nullopt; }
  if (state.MaybeInit.has_value()) { return Nullopt; }

  const auto place = regions::PlaceOf(target, *sm.CurrentScope, meta);
  if (not place.has_value()) { return Nullopt; }

  // A part moved on only some of the paths that met is gone on every path, as a
  // part moved on all of them is. Combine the partial moves and maybe partial
  // moves.
  const auto gone = PartsGone(state);
  if (regions::RegionConsumed(*place, ref, *sm.CurrentScope, gone)) { return Nullopt; }

  // What a destructure took apart in it is dropped field by field.
  auto moved = MovedPathsUnder(gone, place->Steps);
  auto taken_apart = TakenApartPathsUnder(state.TakenApart, place->Steps);

  // Overwritten, what is left of it is destroyed, as at its scope's end: a part
  // moved from inside a value with its own "drop" strands that "drop" (E106).
  RaiseIfGoneStrands(ref, gone, place->Steps, taken_apart, target, sm, meta);
  EnsureDropInstantiated(ref, sm, meta, taken_apart, target);
  return OwnedValue{.Moved = std::move(moved), .TakenApart = std::move(taken_apart)};
}

auto spp::analyse::utils::drop_utils::FieldReadOffTemporary(
  ExpressionAst &expr, ScopeManager &sm, CompilerMetaData &meta)
  -> asts::PostfixExpressionOperatorRuntimeMemberAccessAst* {
  using asts::PostfixExpressionAst;
  using asts::PostfixExpressionOperatorRuntimeMemberAccessAst;
  auto *const postfix = expr.To<PostfixExpressionAst>();
  auto *const field = postfix != nullptr ? postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>() : nullptr;
  if (field == nullptr) { return nullptr; }
  auto *first = postfix;
  while (auto *const inner = first->Lhs->To<PostfixExpressionAst>()) {
    if (inner->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>() == nullptr) { break; }
    first = inner;
  }
  return IsTemporary(*first->Lhs, sm, meta) ? field : nullptr;
}

auto spp::analyse::utils::drop_utils::IsTemporary(
  ExpressionAst &expr, ScopeManager &sm,
  CompilerMetaData &meta) -> bool {
  // A value naming a place belongs to that place; a borrow
  // belongs to whatever it borrows; a value made at compile
  // time never exists at run time.
  // A call is never a place for this: "PlaceOf" derives a method call on a place from its receiver ("v.clone()" is
  // "v", one opaque step in), which is what a borrow the call hands back is reached through. An owned result is a
  // new value all the same, and only the borrow test below lets the call's result go.
  if (meta.InCompTimeValue) { return false; }
  const auto is_call = asts::IsFuncCall(expr);
  if (not is_call and regions::PlaceOf(expr, *sm.CurrentScope, meta).has_value()) { return false; }
  const auto ref = expr.InferTypeRef(sm, meta);
  if (not ref.IsMoveOnly()) { return false; }

  // Dropped where nothing written calls its "drop", so it is instantiated here.
  EnsureDropInstantiated(ref, sm, meta, {}, expr);
  return true;
}

auto spp::analyse::utils::drop_utils::MovedPathsUnder(
  Vec<regions::PlaceAt> const &moves, Vec<regions::PlaceStep> const &prefix)
  -> Vec<Vec<spp::utils::InternedId>> {
  auto moved = Vec<Vec<spp::utils::InternedId>>();
  for (auto const &move : moves) {
    auto const &steps = move.Of->Steps;
    if ((steps.size() <= prefix.size() and not prefix.empty()) or not StartsWith(steps, prefix)) { continue; }
    RaiseIfThroughCall(move);
    moved.emplace_back(steps | genex::views::drop(prefix.size())
      | genex::views::transform([](auto const &step) { return step.Name; }) | genex::to<Vec>());
  }
  return moved;
}

auto spp::analyse::utils::drop_utils::RaiseIfThroughCall(
  regions::PlaceAt const &move) -> void {
  // A recorded move never goes through a method's result, so a moved path is always field names, and what is left of
  // the value is dropped around them. Not a gap left to fill ("drop the rest" of a value moved out of a call's result):
  // - a move of "x.m().a" has no root symbol ("Scope::FindVarSymbolOutermost" stops at a call), so it moves out of the
  //   call's result, a temporary, and nothing is recorded on "x";
  // - an "is" binding over "case x.m() of" is a view of that temporary ("IsTemporary": an owned result is a new value
  //   all the same), not of "x";
  // - only a borrowed result is reached as a step into "x" ("regions::PlaceOf": "v[mut i]" is "v.index_mut(i)"), and
  //   moving out of a borrow is E7.
  // Were one recorded, "x" would still be whole (the call's result is another value) and dropping it whole would be
  // right, but the move would mean one of the rules above has changed: stop rather than guess.
  if (genex::any_of(move.Of->Steps, [](auto const &step) { return step.Opaque; })) {
    Ice(move.Site, "a move recorded through a method's result");
  }
}

auto spp::analyse::utils::drop_utils::IsSelfInItsOwnDrop(
  VariableSymbol const &sym, TypeRef const &ref, ScopeManager &sm, CompilerMetaData &meta) -> bool {
  if (meta.EnclosingFnScope == nullptr or sym.Name->Val != "self" or ref.Symbol == nullptr) {
    return false;
  }
  auto const *const fn = asts::AstAs<FunctionPrototypeAst>(meta.EnclosingFnScope->AstNode);
  return fn != nullptr and IsDestructor(*fn) and FindDropOverload(*ref.Symbol, sm, meta) != nullptr;
}
