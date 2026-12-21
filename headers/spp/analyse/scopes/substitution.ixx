module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct TypeAst);

namespace spp::analyse::scopes {
  /// What a substitution rewrites in a "TypeId" or a "CompId":
  /// type and comp parameters by "ParamId" (0 standing for
  /// "Self", which a key spells rather than identifies), each
  /// to what it is bound to.
  SPP_EXP_CLS struct GenericSubst {
    SPP_ATTR_NODISCARD auto IsEmpty() const -> bool {
      return _Types.empty() and _Comps.empty();
    }

    SPP_ATTR_NODISCARD auto Size() const -> std::size_t {
      return _Types.size() + _Comps.size();
    }

    /// What "pid" is bound to, of either kind; null if nothing.
    SPP_ATTR_NODISCARD auto Find(const std::uint64_t pid) const -> GnId {
      for (auto const &[p, id] : _Types) { if (p == pid) { return id; } }
      for (auto const &[p, id] : _Comps) { if (p == pid) { return id; } }
      return {};
    }

    SPP_ATTR_NODISCARD auto TypeOf(const std::uint64_t pid) const -> TypeId { return Find(pid).Type; }
    SPP_ATTR_NODISCARD auto CompOf(const std::uint64_t pid) const -> CompId { return Find(pid).Comp; }
    SPP_ATTR_NODISCARD auto Has(const std::uint64_t pid) const -> bool { return static_cast<bool>(Find(pid)); }

    /// Bind "pid" to "value", after anything bound already (the
    /// first binding of a parameter is the one read). Null binds
    /// nothing.
    auto Bind(const std::uint64_t pid, const GnId value) -> void {
      if (value.IsType()) { _Types.emplace_back(pid, value.Type); }
      else if (value.IsComp()) { _Comps.emplace_back(pid, value.Comp); }
    }

    /// Bind "pid" to "value" unless it is bound already, in which
    /// case whether the two agree.
    auto BindOrAgree(const std::uint64_t pid, const GnId value) -> bool {
      if (const auto bound = Find(pid)) { return bound == value; }
      Bind(pid, value);
      return true;
    }

    /// Bind "pid" to "value" in place of anything it was bound to.
    auto Rebind(const std::uint64_t pid, const GnId value) -> void {
      Erase(pid);
      Bind(pid, value);
    }

    auto Erase(const std::uint64_t pid) -> void {
      std::erase_if(_Types, [pid](auto const &b) { return b.first == pid; });
      std::erase_if(_Comps, [pid](auto const &b) { return b.first == pid; });
    }

    /// Each binding, types then comp values, each in the order
    /// bound: the order an arguments key is built in.
    auto ForEach(FuncRef<void(std::uint64_t, GnId)> visit) const -> void {
      for (auto const &[p, id] : _Types) { visit(p, id); }
      for (auto const &[p, id] : _Comps) { visit(p, id); }
    }

    /// Whether any binding satisfies "pred".
    SPP_ATTR_NODISCARD auto Any(FuncRef<bool(std::uint64_t, GnId)> pred) const -> bool {
      for (auto const &[p, id] : _Types) { if (pred(p, id)) { return true; } }
      for (auto const &[p, id] : _Comps) { if (pred(p, id)) { return true; } }
      return false;
    }

    /// The bindings of the parameters "keep" accepts.
    SPP_ATTR_NODISCARD auto Only(FuncRef<bool(std::uint64_t)> keep) const -> GenericSubst {
      auto out = GenericSubst();
      ForEach([&](const std::uint64_t pid, const GnId id) { if (keep(pid)) { out.Bind(pid, id); } });
      return out;
    }

  private:
    // Todo: these could be one "Vec<Pair<std::uint64_t, GnId>>" (a parameter's id is unique across both kinds); only
    //  this struct reads them. "ForEach" would then take two passes, types first, as "ArgsIdOfBindings" and "SubstId"
    //  key in that order.
    Vec<Pair<std::uint64_t, TypeId>> _Types;
    Vec<Pair<std::uint64_t, CompId>> _Comps;
  };

  /// How an expression carried out of the scope that wrote it
  /// is read: each type and comp parameter it names is keyed
  /// in "Written", where it is the parameter it names, rewritten
  /// with "Bindings", and read back in "Reading". A default read
  /// in an instantiation's own scope, whose bindings are
  /// registered there, needs no "Bindings": it is written and
  /// read in that scope.
  SPP_EXP_CLS struct ExprSubst {
    GenericSubst Bindings;
    Scope const *Written = nullptr;
    Scope const *Reading = nullptr;

    /// Written and read in one scope (an instantiation's, whose
    /// bindings are registered there), with "bindings" applied
    /// on top.
    static auto In(
      Scope const &scope, GenericSubst bindings = {}) -> ExprSubst;

    /// Written in "written" (in the terms of the parameters
    /// "bindings" binds), read in "reading".
    static auto Across(
      Scope const &written, GenericSubst bindings, Scope const &reading) -> ExprSubst;
  };

  /// Substitute the generics in "id", using the "subst" struct,
  /// creating a new type id. Memoised.
  SPP_EXP_FUN SPP_ATTR_HOT auto SubstituteTypeId(
    TypeId id, GenericSubst const &subst) -> TypeId;

  /// Substitute the generics in "id", using the "subst" struct,
  /// creating a new comp id. Memoised.
  SPP_EXP_FUN auto SubstituteCompId(
    CompId id, GenericSubst const &subst) -> CompId;

  /// Forget every remembered substitution ("SubstituteTypeId",
  /// "SubstituteCompId"), keyed by identities that "ClearTypeIds"
  /// and "ClearCompIds" free: called with them.
  SPP_EXP_FUN auto ClearSubstitutionMemos() -> void;

  /// The parameters a parameter group declares, by identity,
  /// as "ParamsNamedBy" lists a type's.
  SPP_EXP_FUN auto ParamsDeclaredBy(GenericParameterGroupAst const &params) -> TypeIdParams;

  /// "BindingsOfArgs" for the named arguments "args", each read in
  /// "scope": what a type written in the terms of "params" is read
  /// with ("ReadType"). A parameter with no argument is left out.
  SPP_EXP_FUN auto BindArgs(
    GenericParameterGroupAst const &params, Span<Unique<GenericArgumentAst> const> args,
    Scope const &scope) -> GenericSubst;

  /// What the arguments whose identity is "args" ("Scope::ArgsIdOf")
  /// bind, by the parameter each is for (packs marked); one keyed
  /// by spelling or position binds nothing. With "only", just the
  /// parameters it lists, in its order (an instantiation's
  /// arguments binding the parameters of what it instantiates); a
  /// parameter with no argument is left out. The inverse of
  /// "ArgsIdOfBindings".
  SPP_EXP_FUN auto BindingsOfArgs(
    TypeId args, Opt<TypeIdParams const&> only = Nullopt) -> GenericSubst;

  /// The identity of "bindings" as arguments ("Scope::ArgsIdOf"
  /// keys arguments named for the parameters they bind): each
  /// under its parameter, types then comp values, "Self" (0)
  /// left out, each value read where "scope" reads it (a
  /// parameter it names that "scope" binds, as what it binds:
  /// "Scope::ReadIn"). Null when there is nothing bound.
  SPP_EXP_FUN auto ArgsIdOfBindings(
    GenericSubst const &bindings, Scope const &scope) -> TypeId;

  /// The part of "bindings" that binds a parameter "params"
  /// declares: what a match says about one declaration's own
  /// parameters, when its pattern is read where others' are
  /// visible too (an instantiated block's, whose arguments name
  /// the caller's parameters).
  SPP_EXP_FUN auto BindingsFor(
    GenericSubst const &bindings, GenericParameterGroupAst const &params) -> GenericSubst;

  /// Bind "Self" in "subst" (parameter 0) to "self_type", read
  /// in "scope". Only where "Self" is meant to be read as what
  /// a use pinned it to (a default carried to the use); a type
  /// argument otherwise keeps "Self" as written.
  SPP_EXP_FUN auto BindSelf(
    GenericSubst &subst, TypeAst const &self_type, Scope const &scope) -> void;

  /// "type" with "Self" (parameter 0) read as "self", by identity:
  /// "type" itself when either is null or "type" names no "Self".
  SPP_EXP_FUN auto SubstituteSelfId(
    TypeId type, TypeId self) -> TypeId;

  /// What an instantiation binds its class's parameters to, read
  /// off its identity (defaults filled), as a type written in the
  /// class's terms is read with. Empty for anything that is not
  /// a class instance.
  SPP_EXP_FUN auto InstanceBindings(
    TypeRef const &inst) -> GenericSubst;

  /// Pattern matching by identity: whether "given" fits "declared",
  /// binding the parameters "declared" names into "bindings" by
  /// their "ParamId". A parameter binds what is opposite it, the
  /// same each time it is named; an instance's arguments are matched
  /// by the parameter each is for ("FindArgOf"), a tuple's by
  /// position, a trailing variadic parameter taking the rest as
  /// one tuple (or comp pack). "check_variant" lets a variant
  /// pattern take any of its members; "check_constraints" holds a
  /// bound type to its parameter's constraints.
  SPP_EXP_FUN auto UnifyTypeIds(
    TypeId given, TypeId declared, Scope const &given_scope,
    Scope const &declared_scope, GenericSubst &bindings,
    bool check_variant = false, bool check_constraints = true) -> bool;

  /// Whether every comp parameter "bindings" binds meets its constraint, with every binding substituted in, as a type
  /// parameter's are once the match is whole: each atom judged by key ("comp_constraints::JudgeAtom"), once the match is
  /// whole, as an atom can name any parameter of its group. Bound to another declaration's parameters (matching one
  /// overload's pattern into another's, "IsWithin"), an atom is met where their own constraints imply it. One only
  /// folding decides (an opaque "cmp fun" call) is met here, and decided by the checks that fold
  /// ("comp_constraints::FindUnmetCompConstraint"). "UnifyTypeIds" checks it when it checks constraints.
  SPP_EXP_FUN auto CompBindingsMeetConstraints(
    GenericSubst const &bindings) -> bool;

  /// Whether two patterns overlap: either takes the other
  /// ("UnifyTypeIds" one way, then the other), each read in its
  /// own scope. Two blocks over overlapping patterns can both
  /// apply to one type.
  SPP_EXP_FUN auto PatternsOverlap(
    TypeId a, Scope const &a_scope, TypeId b, Scope const &b_scope,
    bool check_constraints = true) -> bool;

}
