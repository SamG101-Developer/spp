module;
#include <spp/macros.hpp>

export module spp.analyse.utils.type_members;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.utils.interner;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::utils::type_members, struct TypePart);
use(spp::asts, struct ClassAttributeAst);
use(spp::asts, struct ClassPrototypeAst);
use(spp::asts, struct CmpStatementAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);

use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableSymbol);

/// A uniform way to handle "parts" of types, making attribute
/// vs indexing a lot easier / cleaner. Provides one way to
/// handle both.
SPP_EXP_CLS struct spp::analyse::utils::type_members::TypePart {
  /// The attribute's name, or the element's index written out
  Shared<IdentifierAst> Step;

  /// Position in the walk, which for a tuple or an array is
  /// the element's index.
  std::size_t Index;

  /// The part's own type, as "Where" reads it (no AST is built:
  /// "Ref.AstIn(*Where)" spells it where one is wanted).
  TypeRef Ref;

  /// The scope that the part's type resolves in.
  Scope const *Where;
};

namespace spp::analyse::utils::type_members {
  /// Get all the parts of a type, either the fields for a type
  /// (and its super types' fields), or the indexes for a tuple
  /// or array, of a type as a value of it holds them (a borrow's
  /// parts are those of the type borrowed). Use the new type part
  /// struct.
  SPP_EXP_FUN auto GetAllParts(
    TypeRef const &ref, Scope const &scope, bool collapse_arrays = false) -> Vec<TypePart>;

  /// Get all the fields on a type, and all of it's super types,
  /// tracking the field, its type, and scope. The scope is so
  /// we know which super class it came from if it's not on the
  /// actual type itself. The type is read there, so it names
  /// what this instance's bindings make it.
  SPP_EXP_FUN auto GetAllAttrs(
    TypeSymbol const &cls_sym) -> Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>>;

  /// Have the class "attr" is an attribute of (a template, for an instance's)
  /// work its attributes out, if it has not and can now, and the instance read
  /// its own from them: what reads one's type asks first
  /// ("VariableSymbol::TypeRefIn").
  SPP_EXP_FUN auto QueryFields(VariableSymbol const &attr) -> void;

  /// Have the class "cls_sym" is checked not to hold itself by value, as what
  /// measures it needs (E15).
  SPP_EXP_FUN auto QueryHoldsNoSelf(TypeSymbol const &cls_sym, ScopeManager const &sm) -> void;

  /// The attribute "name" as written in the class "attr_scope"
  /// is ("GetAllAttrs" gives each attribute's), or nullptr for a
  /// symbol with no written attribute (a generic's).
  SPP_EXP_FUN auto AttrAstOf(
    Scope const &attr_scope, IdentifierAst const &name) -> ClassAttributeAst*;

  /// The positions in "attrs" ("GetAllAttrs") of every attribute
  /// named "name", in order: more than one where two base classes
  /// each declare it, which naming it makes ambiguous.
  SPP_EXP_FUN auto AttrIndicesOf(
    Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>> const &attrs, IdentifierAst const &name)
    -> Vec<std::size_t>;

  /// Check that all the instances of a "cmp" constant, in a
  /// type and its super types it is extending, have a consistent
  /// type.
  SPP_EXP_FUN auto CheckShadowedCmpAgreesInType(
    CmpStatementAst const &cmp_member, Scope &cls_scope,
    Scope const &own_scope) -> void;

  /**
   * Drop everything this module has remembered for the compile: @c GetUnimplementedAbstractMethods' answers (keyed on
   * scope addresses) and @c FindDynHeldByValue's (holding symbols). Neither may outlive the scopes and symbols it
   * names - a later run allocating one at a freed address would otherwise be handed the old answer.
   */
  SPP_EXP_FUN auto ClearCaches()
    -> void;

  /// Collect all the methods on a type that are abstract,
  /// which in turn indicates the type itself is abstract.
  /// Check the abstract methods don't have same signature
  /// overrides on this type or its superimposition classes
  /// upto the base who contains abstract methods.
  SPP_EXP_FUN auto GetUnimplementedAbstractMethods(
    Scope const &type_scope) -> Vec<FunctionPrototypeAst const*>;

  /// Whether an extension block over the type has a member that overrides
  /// nothing. Only a recovering compile carries on past that error, and then a
  /// method the type leaves unimplemented is its consequence, not a second one.
  SPP_EXP_FUN auto HasBadOverride(Scope const &type_scope) -> bool;

  /// Check the members of every extension block over a type about to be
  /// reported as abstract, so one overriding nothing is reported instead. A
  /// recovering compile reports it against its block, and carries on.
  SPP_EXP_FUN auto QueryOverrides(Scope const &type_scope) -> void;

  /// Get the index of a field on its type, so that LLVM
  /// can determine which slot to push data into. Takes into
  /// account hidden fat pointer fields too.
  SPP_EXP_FUN auto GetFieldIndexInType(
    TypeSymbol const &type_sym, IdentifierAst const &field_name) -> std::size_t;

  /// The classes "ref" is superimposed as ("sup Foo ext Bar"),
  /// in the order its sup scopes list them, each read where
  /// "scope" reads it. Empty for a type with no scope of its own
  /// (a generic parameter).
  SPP_EXP_FUN auto SuperClsRefs(
    TypeRef const &ref, Scope const &scope) -> Vec<TypeRef>;

  /// The sup scopes among "sup_scopes" that superimpose a class
  /// ("sup Foo ext Bar"), in order. One is keyed where its own sup
  /// scope reads it ("TypeIdOfSymbol" of its linked symbol there): a
  /// sup type's name can hold a "Self" (as in "S32 ext
  /// Ord[Rhs=Self]") only that scope has a symbol for.
  SPP_EXP_FUN auto SuperClsScopes(
    Vec<Scope*> const &sup_scopes) -> Vec<Scope const*>;

  /// The classes among "sup_scopes" ("SuperClsScopes"), each read
  /// where its own sup scope reads it, with that scope: what a type
  /// is matched as beside itself (a constraint, a call's receiver,
  /// a generic argument's shape). Read anywhere else, a "Self" in
  /// a sup type's name ("S32 ext Ord[Rhs=Self]") has no symbol.
  SPP_EXP_FUN auto SuperClsReads(
    Vec<Scope*> const &sup_scopes) -> Vec<Pair<TypeRef, Scope const*>>;

  /// "UnifyTypeIds" for "given", else for the first of the classes
  /// it is superimposed as ("SuperClsReads") that fits "declared":
  /// what a type is matched as beside itself. "bindings" holds that
  /// match's bindings, or, when none fits, what matching "given"
  /// itself left.
  SPP_EXP_FUN auto UnifyInHierarchy(
    scopes::TypeId given, Scope const &given_scope, scopes::TypeId declared, Scope const &declared_scope,
    scopes::GenericSubst &bindings, bool check_variant, bool check_constraints) -> bool;

  /// The free generics a super class "cls" of the type whose scope is
  /// "type_scope" names: its sup blocks' parameters their heads do not
  /// name ("T" in "sup [T] Mk ext Tag[T]", "sup_blocks::
  /// CallBoundParamsOf"). Unbound where the class is read, each stands
  /// for any type meeting its constraints. An enclosing declaration's
  /// generic ("T" in a closure's "FunMut[(T,), T]") is not one.
  SPP_EXP_FUN auto FreeGnsOf(
    scopes::TypeId cls, Scope const &type_scope) -> Vec<std::uint64_t>;

  /// Whether "wanted" is an instance of super class "cls" (read in
  /// "cls_scope", its "Self" already read as the type) once its "free"
  /// generics ("FreeGnsOf") are solved: "sup [T] Mk ext Tag[T]" makes
  /// "Mk" a "Tag[U64]". Each solved generic meets its constraints when
  /// "check_constraints" is set. False when "free" is empty.
  SPP_EXP_FUN auto UnifySuperClsFreeGns(
    scopes::TypeId cls, Scope const &cls_scope, Vec<std::uint64_t> const &free, scopes::TypeId wanted,
    Scope const &wanted_scope, bool check_variant, bool check_constraints) -> bool;

  /// How many pointers a value of the type "ref" is: 2 for the
  /// "Fun*" family (and a "$" mock of one), a { fn_ptr, env_ptr }
  /// pair; 1 for "Gen"/"GenOnce", the bare "llvm.coro.begin"
  /// handle; 0 for anything else. The one place this is decided:
  /// lowering such a type ("RegisterLlvmTypeInfo") and the fields
  /// a class superimposing one gets prepended
  /// ("GetSuperimposedFatPointerFieldCount") both read it.
  SPP_EXP_FUN auto FatPointerWidthOf(
    TypeRef const &ref, Scope const &scope) -> std::size_t;

  /// Get the number of synthetic fat-pointer fields on this
  /// type: those of the first "Fun*"/"Gen*" type it superimposes
  /// ("FatPointerWidthOf"), prepended ahead of its own declared
  /// fields. The fat pointer fields are always at the start of
  /// the types for simplicity.
  SPP_EXP_FUN auto GetSuperimposedFatPointerFieldCount(
    TypeSymbol const &type_sym) -> std::size_t;

  /// The first type a value of @p ref holds by value (itself
  /// included) that @p matches: as a tuple or array element, a
  /// variant member, or an attribute, at any depth. A borrow or
  /// a pointer holds nothing by value ("Vec[T]" keeps its "T"s
  /// behind "RawBuf"'s pointer). No type when nothing matches.
  SPP_EXP_FUN auto FindHeldByValue(
    TypeRef const &ref, Scope const &scope,
    FuncRef<bool(TypeRef const &)> matches) -> TypeRef;

  /// The first "dyn" type ("Dyn[W]") a value of @p ref holds by
  /// value, as "FindHeldByValue" finds it; no type when none is.
  SPP_EXP_FUN auto FindDynHeldByValue(
    TypeRef const &ref, Scope const &scope) -> TypeRef;

  /// The type a "dyn" type is written over: "W" for "Dyn[W]"
  /// ("dyn W", borrowed or not), without a convention. No type
  /// when @p ref is not a "dyn" type.
  SPP_EXP_FUN auto DynTargetOf(
    TypeRef const &ref, Scope const &scope) -> TypeRef;

  /// The type whose members a value of type @p ref has: the type a "dyn"
  /// type is written over ("W" for "dyn W", known only as that), else the
  /// type itself.
  SPP_EXP_FUN auto MemberOwnerOf(
    TypeRef const &ref, Scope const &scope) -> TypeSymbol*;

  /// The pointees of two of the same smart pointer by value ("Single[Label]"
  /// and "Single[dyn Widget]"), which differ in their first argument only:
  /// the value's, then the target's. None for any other pair.
  SPP_EXP_FUN auto SmartPointees(
    TypeRef const &value, TypeRef const &target, Scope const &scope) -> Opt<Pair<TypeRef, TypeRef>>;

  /// The written type of the first attribute that holds the type
  /// itself by value, directly or through anything it holds by
  /// value, making the type infinitely large; null if none does.
  SPP_EXP_FUN auto FindRecursiveAttrType(
    ClassPrototypeAst const &type, ScopeManager const &sm) -> Shared<TypeAst>;

  /// The number of elements an index can reach in a tuple or an array: a tuple's
  /// arguments, an array's compile-time "n" (its own binding, however written).
  /// An index below it is in bounds. None for any other type, and for an array
  /// whose length is a generic, which each instance knows.
  SPP_EXP_FUN auto IndexBoundOf(
    TypeRef const &ref, Scope const &scope) -> Opt<std::size_t>;

  /// Get the nth type of a tuple, or for an array, all the types
  /// are the same: read off the instance's identity, where its
  /// scope reads it.
  SPP_EXP_FUN auto GetNthTypeOfIndexableType(
    std::size_t index, TypeRef const &ref, Scope const &scope) -> TypeRef;

  /// A variant's members as types, as its identity has them:
  /// flattened, without duplicates and in their tags' order
  /// ("VariantMemberRefs"), each spelled from its identity.
  SPP_EXP_FUN auto VariantMembers(
    TypeAst const &type, Scope const &scope) -> Vec<Shared<TypeAst>>;

  /// A variant's members as resolved types: flattened through nested
  /// variants and without duplicates, none for a non-variant. What a
  /// reader that needs the members' symbols, not their names, asks.
  SPP_EXP_FUN auto VariantMemberRefs(
    TypeRef const &ref, Scope const &scope) -> Vec<TypeRef>;

  /// A step of a place into a variant, as one of its members (what
  /// an "is" narrowed it to): "o.<Some[Pair]>.val" is the payload
  /// of "o", held as "Some[Pair]". Valid only where the variant is
  /// known to hold that member.
  SPP_EXP_FUN auto VariantMemberStep(
    TypeRef const &member) -> spp::utils::InternedId;

  /// The member of the variant "ref" that "step" names
  /// ("VariantMemberStep"), if it names one.
  SPP_EXP_FUN auto VariantMemberAt(
    TypeRef const &ref, spp::utils::InternedId step, Scope const &scope) -> Opt<TypeRef>;
}
