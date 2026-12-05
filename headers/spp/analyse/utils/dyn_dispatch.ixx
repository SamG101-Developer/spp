module;
#include <spp/macros.hpp>

export module spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.overload_resolution;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct FunctionPrototypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

/// Calls through a "dyn" type: which methods a vtable has slots for, in which order, and which copy of each a concrete
/// type's vtable holds.
namespace spp::analyse::utils::dyn_dispatch {
  /// The slots every vtable has before its methods, in order: the helper
  /// destroying a value in place, the value's size, and its alignment.
  SPP_EXP_CMP constexpr auto kVtableDropSlot = 0uz;
  SPP_EXP_CMP constexpr auto kVtableSizeSlot = 1uz;
  SPP_EXP_CMP constexpr auto kVtableAlignSlot = 2uz;
  SPP_EXP_CMP constexpr auto kVtableHeaderSlots = 3uz;

  /// Why "proto" cannot be called through a "dyn" type: the part of
  /// its declaration ruling it out, and what that part does. None
  /// when a vtable slot can hold it. A caller holding only a pointer
  /// to some value of an unknown type cannot pass it by value, give
  /// it a second value of the same type, pick one of a family of
  /// functions, call what has no value to dispatch on, or receive a
  /// value of its size. Judged on the template, as an instantiation
  /// has dropped the generic parameters it was made for.
  SPP_EXP_FUN auto WhyNotDispatchable(FunctionPrototypeAst const &proto) -> Opt<Pair<Ast const*, StrView>>;

  /// The methods of "w" a vtable for "dyn w" has slots for, in slot
  /// order: each method "w" has (overrides applied, "MethodsOf"),
  /// in the order its "sup" blocks declare them, less any that is
  /// not dispatchable. Every vtable for "dyn w" has this shape.
  SPP_EXP_FUN auto SlotsOf(TypeSymbol const &w) -> Vec<overload_resolution::MethodEntry>;

  /// The slot of "dyn w"'s vtables that "method" (a method a call
  /// on a "dyn w" resolved to, "SlotsOf" order) is in, counted from
  /// the first method slot. None when it has none.
  SPP_EXP_FUN auto SlotIndexOf(TypeSymbol const &w, FunctionPrototypeAst const &method) -> Opt<std::size_t>;

  /// A method's signature with its receiver erased: "self"'s
  /// convention, then each parameter's and the return type, fully
  /// qualified. What a call through a vtable slot and the function in
  /// it are both checked by (control-flow integrity): a concrete
  /// type's copy and the declared method differ only in "Self", which
  /// a dispatchable signature names nowhere else.
  SPP_EXP_FUN auto SlotSignature(FunctionPrototypeAst const &proto) -> Str;

  /// What coercing "value" into "target" makes a vtable for, if it
  /// makes one: the concrete type and the type "dyn" is written over,
  /// both bare. A borrow into a borrow of a "dyn" type ("&Label" into
  /// "&dyn Widget"), or a by-value "!smart_pointer" (or "NonNull")
  /// into the same one pointing at a "dyn" type ("Single[Label]" into
  /// "Single[dyn Widget]"). "dyn" to "dyn" makes none (a cast).
  SPP_EXP_FUN auto DynCoercion(
    TypeRef const &value, TypeRef const &target, Scope const &scope) -> Opt<Pair<TypeRef, TypeRef>>;

  /// What coercing "value" into "target" upcasts, if it is an upcast:
  /// the type each "dyn" type is written over, "w" and its supertype "s"
  /// ("&dyn Label" into "&dyn Widget", "Single[dyn Label]" into
  /// "Single[dyn Widget]"), both bare.
  SPP_EXP_FUN auto DynUpcast(
    TypeRef const &value, TypeRef const &target, Scope const &scope) -> Opt<Pair<TypeRef, TypeRef>>;

  /// The supertypes "w"'s vtables have a slot for (the upcasts analysed out
  /// of "dyn w"), in slot order, after its methods: each slot holds the same
  /// concrete type's vtable for that supertype.
  SPP_EXP_FUN auto UpcastsOf(TypeRef const &w) -> Vec<TypeRef>;

  /// The slot of "w"'s vtables holding the vtable for the supertype "s"
  /// ("UpcastsOf"), counted from the vtable's start. None when no upcast to
  /// it was analysed.
  SPP_EXP_FUN auto UpcastSlotIndex(TypeRef const &w, TypeRef const &s) -> Opt<std::size_t>;

  /// The analysis twin of a coercion into a "dyn" type: a borrow into a
  /// borrow ("&Label" into "&dyn Widget") or a smart pointer into the same
  /// one ("DynCoercion") makes "Label"'s vtable for "dyn Widget"
  /// ("RequireVtableFor"); an upcast ("DynUpcast") records the supertype,
  /// giving every vtable for the subtype one for it. Nothing for any other
  /// pair, or for a value whose type is not yet concrete.
  SPP_EXP_FUN auto RequireVtable(
    TypeRef const &value, TypeRef const &target, ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// Make "concrete"'s vtable for "dyn w" (both bare) if not made: require
  /// each slot's copy and the destructor, and the vtable for each supertype
  /// "w" is upcast to. For what reads a vtable no coercion need have made
  /// ("is_exactly").
  SPP_EXP_FUN auto RequireVtableFor(
    TypeRef const &concrete, TypeRef const &w, ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// The copies "RequireVtableFor" recorded for a "concrete" value
  /// coerced into "dyn w" (both bare identities), in slot order; a
  /// null entry is a slot "concrete" has no copy for. Null when no
  /// such coercion was analysed.
  SPP_EXP_FUN auto VtableSlots(
    TypeRef const &concrete, TypeRef const &w) -> Vec<FunctionPrototypeAst*> const*;

  /// Forget every recorded vtable, with the compile's scopes.
  SPP_EXP_FUN auto ClearVtables() -> void;
}
