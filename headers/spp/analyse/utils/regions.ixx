module;
#include <spp/macros.hpp>

export module spp.analyse.utils.regions;
import spp.asts.site;
import spp.utils.interner;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::regions, enum class MemRegionRelation);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::analyse::utils::regions {
  /// A single step into a place. This represents either a field access, or
  /// numbered tuple access, into some storage. The field is interned here for
  /// faster operations. A method call's step is "opaque": the borrow it returns
  /// may point anywhere inside its receiver, so it overlaps every other step
  /// from that receiver rather than being disjoint. For example, "a[mut index]"
  /// has a runtime index, so we can't know the subregion being borrowed from.
  SPP_EXP_CLS struct PlaceStep {
    spp::utils::InternedId Name;
    bool Opaque = false;
    auto operator==(PlaceStep const &) const -> bool = default;
    auto operator<=>(PlaceStep const &) const = default;
  };

  /// A "place" is the root variable symbol, and the steps taken (ie via fields)
  /// to reach an inner section. The "place steps" are interned.
  SPP_EXP_CLS struct Place {
    VariableSymbol *Root = nullptr;
    Vec<PlaceStep> Steps;
    auto operator==(Place const &) const -> bool = default;
    auto operator<=>(Place const &) const = default;
  };

  /// A "place at" is just a "place", at a "site". This is used in the partial
  /// moves list on a symbols memory state for example, to store the partial
  /// move itself, and where that partial move was taken.
  SPP_EXP_CLS struct PlaceAt {
    asts::Site Site;
    Opt<Place> Of;

    PlaceAt();
    PlaceAt(asts::Site site, Opt<Place> of);
    PlaceAt(PlaceAt const &);
    PlaceAt(PlaceAt &&) noexcept;
    auto operator=(PlaceAt const &) -> PlaceAt&;
    auto operator=(PlaceAt &&) noexcept -> PlaceAt&;
    ~PlaceAt();
  };
}

SPP_EXP_CLS enum class spp::analyse::utils::regions::MemRegionRelation {
  Disjoint, // Non overlapping regions of memory: "a" vs "b" or "a.b" vs "a.c"
  Contains, // The first place has a region containing the second: "a" vs "a.b"
  ContainedBy, // The first place's region is contained by the second: "a.b" vs "a"
  Overlapping, // Neither holds the other, but an opaque step may reach the other: "a.f()" vs "a.b"
};

namespace spp::analyse::utils::regions {
  /// The place an expression names, within the "scope". The root variable will
  /// be the outermost symbol for the ast, followed by a step per attribute or
  /// method called. Nothing for a placeless value (a temporary or a literal).
  SPP_EXP_FUN auto PlaceOf(
    Ast const &ast, Scope const &scope, CompilerMetaData const &meta) -> Opt<Place>;

  /// Whether "sym" is a view. An "is" binding, naming a part of its owner, so a
  /// place rooted at it is that part of the owner.
  SPP_EXP_FUN auto IsView(VariableSymbol const &sym) -> bool;

  /// How two places relate: disjoint unless they hang off the
  /// same variable and one's steps begin with the other's; then
  /// the one with fewer steps contains the other ("a" contains
  /// "a.b", and a place contains itself).
  SPP_EXP_FUN auto Relate(
    Place const &p1, Place const &p2) -> MemRegionRelation;

  /// "PlaceOf" kept with the expression it was taken from. Bind
  /// the ast alongside the result of "PlaceOf" with the ast and
  /// scope.
  SPP_EXP_FUN auto PlaceAtOf(
    Ast const &ast, Scope const &scope, CompilerMetaData const &meta) -> PlaceAt;

  /// The opaque step a generator's yield is reached through ("res"): what
  /// it yields may point anywhere in it.
  SPP_EXP_FUN auto ResStep() -> PlaceStep;

  /// What a borrow "through" (rooted at a holder of loans) reaches of a place
  /// "held" that the holder borrows: "held" with the steps "through" takes
  /// below its root. A read off a "GenOnce" frame ("v[i]", the frame's opaque
  /// "res" step) reaches into what the frame borrows ("v"), not "v" whole.
  SPP_EXP_FUN auto Reached(
    PlaceAt const &held, Opt<Place> const &through) -> PlaceAt;

  /// Whether two places share memory: one is, or holds, the
  /// other. A value naming no place (a temporary) shares none.
  SPP_EXP_FUN auto Overlap(
    PlaceAt const &p1, PlaceAt const &p2) -> bool;

  /// The first part of a value that a destructure has not
  /// accounted for, and would otherwise silently drop. Copyable
  /// parts are ignored, following usual memory rules, and a
  /// value who has all fields copyable will never provide a
  /// response here.
  SPP_EXP_FUN auto FirstUnaccountedPart(
    VariableSymbol const &sym, Place const &region, ScopeManager const &sm) -> Str;

  /// Check if an ast is an attribute access ("a.b") whose outermost part names
  /// a variable. Assignment and moves apply the attribute mutability/memory
  /// rules to it.
  SPP_EXP_FUN auto IsAttr(Ast const &expr, ScopeManager const &sm) -> bool;

  /// The type of the place "steps" names after "count" of its
  /// steps ("type_members::GetAllParts"), and the scope it
  /// resolves in; a count of zero is the root itself. No type when
  /// a step has no such part.
  SPP_EXP_FUN auto DescendToPart(
    TypeRef const &root, Scope const &root_scope, Vec<PlaceStep> const &steps,
    std::size_t count) -> Pair<TypeRef, Scope const*>;

  /// Whether everything the place "region" owns has been
  /// consumed, given every partial move recorded against its
  /// symbol, either directly or by all of its non-copyable parts.
  /// The first part left over is written to "unaccounted".
  SPP_EXP_FUN auto RegionConsumed(
    Place const &region, TypeRef const &type, Scope const &scope, Vec<PlaceAt> const &moves,
    Opt<Str&> unaccounted = Nullopt, bool descend_regardless = false) -> bool;
}
