module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.symbols;
import spp.analyse.scopes.instances;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.memory_state;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.asts.utils.visibility;
import spp.codegen.llvm_sym_info;
import spp.utils.interner;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct AliasInfo);
use(spp::analyse::scopes, struct Symbol);
use(spp::analyse::scopes, struct NamespaceSymbol);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::scopes, struct PackInfo);
use(spp::analyse::scopes, struct CompConstraintAtom);
use(spp::analyse::scopes, enum class VariableKind);
use(spp::analyse::scopes, enum class TypeKind);
use(spp::asts, struct AnnotationAst);
use(spp::asts::mixins, struct VisibilityAst);
use(spp::asts, struct ClassPrototypeAst);
use(spp::asts, struct CmpStatementAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TypeIdentifierAst);
use(spp::asts, struct TypeStatementAst);
use(spp::codegen, class Abi);

use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts::utils, Visibility);
use_alias(spp::codegen, LlvmTypeSymbolInfo);

/// A resolved type, containing the symbol it is represented by, convention
/// information, "!" information, its interned "id", etc.
SPP_EXP_CLS struct spp::analyse::scopes::TypeRef {
  /// How to behave when an identity has nothing filed under it when read in a
  /// certain scope. Either no symbol (null), the symbol the search started from
  /// (open), or create the symbol.
  enum class OnMissing : std::uint8_t { Null, Open, Make };

  /// No type: what an expression with "Null", or a name that did not resolve,
  /// answers with.
  TypeRef() = default;

  /// The type's symbol, as the lookup found it; nullptr when the type resolved
  /// to none.
  TypeSymbol *Symbol = nullptr;

  /// How the value is held. "MOV" is no convention, as "ConventionAst" compares
  /// it. Can be "&" or "&mut" too.
  ConventionTag Conv = ConventionTag::MOV;

  /// Whether the type is "!". This is a single flag so comparisons and lookups
  /// don't have to be run every time we need to check it.
  bool IsNever = false;

  /// The type's identity without its convention. Two references are one type
  /// exactly when these are equal and so are their conventions. Present
  /// whenever "Symbol" is.
  TypeId Id = nullptr;

  /// Resolves a type ast, as written or inferred, where "scope" reads it. The
  /// symbol is found by the type's stamp or by name; an instantiation not made
  /// from here yet is made now, and an alias is followed to its target. The
  /// convention and "!" are set to the ones written on the type ast. Used
  /// whenever the type is an ast: parameter, attribute and return types,
  /// annotations, inferred expression types.
  static auto Of(TypeAst const &type, Scope const &scope) -> TypeRef;

  /// Wraps a symbol a lookup already found (a class, a super class, a template,
  /// a parameter, a binding). Its identity is read through the scope's bindings
  /// with "Scope::ReadIn". The symbol filed under that identity is the answer;
  /// when there is none, "missing" says what to do. An alias is followed to its
  /// target. Used when the symbol is in hand and the type ast is not, or would
  /// only be rebuilt to resolve it again.
  static auto Of(
    TypeSymbol &sym, Scope const &scope, Opt<ConventionTag> conv = Nullopt,
    OnMissing missing = OnMissing::Make) -> TypeRef;

  /// Looks up the symbol filed under an identity, where "scope" reads it. The
  /// identity is taken as already in scope's terms (not read through its
  /// bindings), and nothing is made or substituted: an identity with nothing
  /// filed under it, or one holding "Self", gives no type. Used for an identity
  /// built or substituted already, when only an existing instantiation is
  /// wanted. To read one into a scope, or to make what is missing, use "ReadIn"
  /// or "Substitute" on a "TypeRef" instead.
  static auto Of(
    TypeId id, Scope const &scope, Opt<ConventionTag> conv = Nullopt,
    Opt<bool> never = Nullopt) -> TypeRef;

  /// "Of" for an identity read to be used (a constraint checked against it): what
  /// is filed under it, else made, as "Of" for a written type makes it. One holding
  /// "Self" is the one filed where "Self" is bound; a template over its own
  /// parameters ("GnSelfId") is the template.
  static auto FindOrMake(TypeId id, Scope const &scope) -> TypeRef;

  /// "ForKindCheck" for a written type: what its head names here
  /// ("Vec" for "Vec[Str]"), held as written, so a borrow or "!"
  /// stays one and the same checks reject it. No instance is
  /// looked up or made; no type for "!" or a name that does not
  /// resolve.
  ///
  /// Use it to give a written type to the kind checks
  /// ("type_predicates::IsTypeTuple(TypeRef::ForKindCheck(type,
  /// scope), scope)").
  static auto ForKindCheck(
    TypeAst const &type, Scope const &scope) -> TypeRef;

  /// Wraps "sym" for a question about what kind of type it is
  /// ("IsA", "Template", "type_predicates::IsType*"), not for
  /// use as a type. Its identity is read through "scope"'s
  /// bindings as "Of" reads it, but no instantiation is looked
  /// up or made: the symbol stays "sym" (or an alias's target,
  /// found without making it), which may be the open template
  /// rather than the instance. Always by value and never "!", so
  /// a binding to "&Vec" is a "Vec".
  ///
  /// Use it for kind checks, and always while the "sup" scopes
  /// are being attached, where making an instance must not
  /// happen. Never use the result as a value's type.
  static auto ForKindCheck(
    TypeSymbol const &sym, Scope const &scope) -> TypeRef;

  /// "ForKindCheck" for the type a scope belongs to (its
  /// "Scope::LinkedTypeSymbol", which it must have), read in
  /// that scope.
  ///
  /// Use it inside a class or "sup" block to ask what the
  /// enclosing type is ("is this block's type a Drop?").
  static auto ForKindCheck(
    Scope const &scope) -> TypeRef;

  /// This type read where "scope" reads it ("Scope::ReadIn"): a parameter as that scope binds it, an open
  /// instantiation under its bindings; its convention and "!" kept. A symbol's own scope is not read through (it binds
  /// the symbol's parameters to its arguments, which would read one level further each time). Nothing filed under the
  /// read identity is answered as "missing" says.
  SPP_ATTR_NODISCARD auto ReadIn(Scope const &scope, OnMissing missing = OnMissing::Open) const -> TypeRef;

  /// "ReadIn" with "subst" applied to this type's identity first ("SubstituteTypeId"): this type, written in the terms
  /// of the parameters "subst" binds, read where "scope" reads it.
  SPP_ATTR_NODISCARD auto Substitute(
    GenericSubst const &subst, Scope const &scope, OnMissing missing = OnMissing::Open) const -> TypeRef;

  /// The template this type instantiates: for an instantiation,
  /// the one its identity's head names ("HeaderOf"; "Vec" for
  /// "Vec[Str]", the variant template for a variant); for a
  /// binding, parameter or "Self", the template of what it
  /// stands for.
  SPP_ATTR_NODISCARD auto Template() const -> TypeSymbol*;

  /// Whether this type instantiates the precompiled template
  /// "tmpl" ("std::tuple::Tup", ...), as "Template" reads it.
  /// The template must be from the precompiled types.
  SPP_ATTR_NODISCARD auto IsA(TypeAst const &tmpl, Scope const &scope) const -> bool;

  /// Whether "that" is the same type held the same way: the
  /// same identity and convention. Nothing matches a no-type.
  SPP_ATTR_NODISCARD auto SameAs(TypeRef const &that) const -> bool;

  /// A reverse builder to create a type ast of its own, under
  /// its convention: its symbol's qualified name, else what
  /// its identity names where "scope" reads it. Null for no-types.
  SPP_ATTR_NODISCARD auto AstIn(Scope const &scope) const -> Shared<TypeAst>;

  /// "AstIn" without the copy where it can: a type held by value is
  /// its symbol's cached qualified name itself, shared. Only for a
  /// reader that never changes it (one the analysis of an
  /// assignment target reads, as "let" hands its written type).
  SPP_ATTR_NODISCARD auto ViewIn(Scope const &scope) const -> Shared<TypeAst>;

  SPP_ATTR_NODISCARD auto IsBorrowed() const -> bool {
    return Conv != ConventionTag::MOV;
  }

  /// Whether a value of this type, held this way, moves when used (and so is dropped where its owner ends, if nothing
  /// moved it on). A borrow belongs to whoever it borrows, a "Copy" value leaves the original in place, and a "!" value
  /// never exists. No type is not move-only.
  SPP_ATTR_NODISCARD auto IsMoveOnly() const -> bool;

  /// Whether using a value of this type, held this way, by name copies it, leaving the original in place: a "Copy"
  /// type held by value. A borrow, shared or not, is used up where it is passed or bound by name ("f(a)", "let b = a");
  /// "&a" / "&mut a" lends it instead. Not "not IsMoveOnly()": a borrow is used up, but owns nothing to drop.
  SPP_ATTR_NODISCARD auto IsCopy() const -> bool;

  /// The same type held by value ("Str" for "&Str"), without the
  /// clone a type's own "WithoutConvention" makes.
  SPP_ATTR_NODISCARD auto WithoutConvention() const -> TypeRef {
    auto out = *this;
    out.Conv = ConventionTag::MOV;
    return out;
  }

  /// The same type held under "conv".
  SPP_ATTR_NODISCARD auto WithConvention(const ConventionTag conv) const -> TypeRef {
    auto out = *this;
    out.Conv = conv;
    return out;
  }

  /// The symbol a kind check ("type_predicates") reads: none for
  /// a borrow or "!", which no template matches.
  SPP_ATTR_NODISCARD auto KindSymbol() const -> TypeSymbol* {
    return IsBorrowed() or IsNever ? nullptr : Symbol;
  }

private:
  /// The one way to a reference with a type: "resolved" is what the
  /// lookup found, "id" its identity where it was found.
  TypeRef(Opt<TypeSymbol&> resolved, TypeId id, ConventionTag conv, bool never);

  /// A reference to what "id" names where "scope" reads it: the
  /// symbol filed under it; else as "missing" says - none, "open"
  /// (the open instantiation a lookup reached), or made there
  /// first from "open" when it can be, else "open".
  static auto FromId(
    Scope const &scope, TypeId id, Opt<TypeSymbol&> open, ConventionTag conv, bool never,
    OnMissing missing = OnMissing::Make) -> TypeRef;
};

namespace spp::analyse::scopes {
  /// The template a precompiled template type (like "Tup")
  /// names, found from "scope" on first query and cached
  /// for the "common_types_precompiled::TEMPLATE_SYMBOLS".
  /// ONLY USE FOR PRECOMPILED TYPES (TUP/VAR/etc).
  SPP_EXP_CLS auto PrecompiledTemplate(
    TypeAst const &tmpl, Scope const &scope) -> TypeSymbol*;

  /// The convention a tag stands for, as a node of its own ("&mut" or "&"); null for "MOV", which is no convention
  /// written. The inverse of "ConventionAst::Tag": how a held type's convention is written back onto its name.
  SPP_EXP_CLS auto ConventionAstOf(
    ConventionTag tag) -> Unique<ConventionAst>;

  /// Whether a value held with "given" fits where "declared" is: the same,
  /// or "&mut" given for "&". A move fits only a move. "declared" first.
  SPP_EXP_CLS auto ConventionFits(
    ConventionTag declared, ConventionTag given) -> bool;
}

/// The base symbol type for all symbol variations to inherit
/// from. This provides a common interface for them, and some
/// abstract method that must be implemented by all derived
/// classes.
SPP_EXP_CLS struct spp::analyse::scopes::Symbol : EnableLocalSharedFromThis<Symbol> {
  SPP_GCC_VTABLE_FIX_BASE

  virtual ~Symbol();

  /// Simple function determining whether the symbol actually
  /// needs to be deeply copied, or we can do a shallow copy and
  /// it will act the same. Good optimization for cloning.
  SPP_ATTR_NODISCARD virtual auto NeedsDeepCopy() const -> bool = 0;

  /// Add a customized "shared_from_this()" implementation for
  /// derived classes. This allows a simple way to get the shared
  /// version of this struct, downcast to any of the specialised
  /// symbols.
  template <typename Derived = Symbol>
  SPP_ATTR_NODISCARD auto SharedFromThis() -> Shared<Derived> {
    if constexpr (std::is_same_v<Derived, Symbol>) { return shared_from_this(); }
    else { return spp::static_shared_cast<Derived>(shared_from_this()); }
  }
};

/// The namespace symbol is the simplest symbol, and allows the
/// discovery of a nested module namespace from a given module
/// scope.
SPP_EXP_CLS struct spp::analyse::scopes::NamespaceSymbol final : Symbol {
  SPP_GCC_VTABLE_FIX

  /// The name of the namespace; this will be the same as the
  /// namespace scope whom this symbol represents.
  Shared<IdentifierAst> Name;

  /// The namespace scope that this symbol represents. This
  /// symbol will be the "LinkedNamespaceSymbol" on the linked scope.
  Scope *LinkedScope;

  /// For a top-level namespace, who shipped the modules in it:
  /// the "vcs" dependency, by folder name, or none for the
  /// project ("Module::Owner").
  Opt<Str> Owner;

  /// For a top-level namespace, the dependencies its owner declares
  /// ("Module::Declares"), which are the ones its modules can name.
  Vec<Str> Declares;

  /// Whether this top-level namespace is an ffi package, which
  /// only its owner's modules can name what is in.
  bool IsFfiPackage = false;

  NamespaceSymbol(Shared<IdentifierAst> name, Scope *scope);
  NamespaceSymbol(NamespaceSymbol const &that);
  ~NamespaceSymbol() override;

  /// A namespace symbol never needs to be deep copied - nothing
  /// is ever mutated and shared.
  SPP_ATTR_NODISCARD auto NeedsDeepCopy() const -> bool override;

};

/// What a variable symbol names. Several different things share
/// the variable table, and this is how they are told apart,
/// rather than by which other fields happen to be set.
SPP_EXP_CLS enum class spp::analyse::scopes::VariableKind {
  Local, // A "let" binding or a function parameter.
  Temporary, // A "$" desugaring temporary, never written by the programmer.
  Import, // A "use" import whose target is not found yet; takes the target's kind in stage 3.
  Capture, // A closure's capture, owned by the closure's environment. Not "Local": the closure, not its body, drops it, and "is" checks skip it.
  FlowNarrowing, // A narrowed view of another symbol's value, from a case pattern. Not "Local", as "Capture".
  Attribute, // A class attribute, reached with ".".
  Constant, // A "cmp" constant, reached with "::".
  FnMock, // A function's "$" mock constant, reached with "." or "::".
  GnCompParam, // A comp generic parameter, not yet bound.
  GnCompArg, // A comp generic bound to an argument.
};

/// What a type symbol names, the counterpart of "VariableKind".
/// Whether a generic is bound, and to what, is still read off
/// its "LinkedScope" and "BoundTypeId" - a binding to another
/// generic behaves like an unbound one, which no kind captures.
SPP_EXP_CLS enum class spp::analyse::scopes::TypeKind {
  Cls, // A class, or an instantiation of one.
  Alias, // A "type" statement or a "use" of a type; see "AliasInfo".
  Self, // The "Self" of a class, "sup" block or alias.
  GnTypeParam, // A generic type parameter, not yet bound.
  GnTypeArg, // A generic type parameter bound to an argument.
  FnMock, // A function's "$" mock class, which its overloads are superimposed over.
  ClosureMock, // A closure's "$closure" mock class, with its function type attached directly.
};

namespace spp::analyse::scopes {
  /// A fresh identity for a generic parameter's symbol, never
  /// zero; this is param id. Declared "extern C++" like the
  /// rest of this module. 0 is pseudo-reserved for "Self".
  SPP_EXP_CLS auto NextGnParamId() -> std::uint64_t;

  /// File a generic type parameter under its "ParamId", so the
  /// "TypeId" of a type naming it can answer with it Ids are
  /// never reused within a process.
  SPP_EXP_CLS auto RegisterGnTypeParam(TypeSymbol &param) -> void;

  /// The generic type parameter filed under "id", if any.
  SPP_EXP_CLS SPP_ATTR_HOT auto FindGnTypeParamById(std::uint64_t id) -> TypeSymbol*;

  /// Forget every registered parameter, of both kinds: they belong to one compilation's scopes, which are freed
  /// after it ("ScopeTree"). Ids are not reused, so nothing later asks for one.
  SPP_EXP_CLS auto ClearGnParams() -> void;

  /// As "RegisterGnTypeParam", for a comp parameter.
  SPP_EXP_CLS auto RegisterGnCompParam(VariableSymbol &param) -> void;

  /// The comp parameter filed under "id", if any.
  SPP_EXP_CLS auto FindGnCompParamById(std::uint64_t id) -> VariableSymbol*;

  /// The parameter a function's variadic pack ("..xs") is bound through, which no generic parameter declares: the
  /// "VariadicPackOf.." argument its instantiations are keyed by ("packs::FnVariadicParamName"). Minted once per pack,
  /// named "name", so an argument for it is keyed by identity as any other parameter's is.
  SPP_EXP_CLS auto GnPackParamId(void const *pack, Str const &name) -> std::uint64_t;

  /// The name of the parameter "id" identifies, as an argument for it is written: "Self" for 0, else the type or comp
  /// parameter's name, else a variadic pack's ("GnPackParamId"). How a key's argument, which holds only the identity,
  /// is spelled again (in a type's name, a mangled name, and a stable order).
  SPP_EXP_CLS auto ParamNameOf(std::uint64_t id) -> Str;

  /// The arguments an instance's identity holds, a pack's list (type or comp) spliced in as its elements,
  /// positionally, as written ("Tup[A, Ts]" is "A", then each of "Ts"). None for anything but an instance.
  SPP_EXP_CLS auto SplicedArgsOf(TypeId id) -> Vec<TypeIdArg>;

  /// The identity a type symbol stands for wherever it is named, as a type written naming it means it: a parameter
  /// (or a binding of one) is that parameter, read through the reader's bindings ("Scope::ReadIn"); "Self" is "Self";
  /// an instantiation is the identity it is filed under; anything else (a class, a template, an alias) is itself.
  SPP_EXP_CLS auto NameTypeIdOf(TypeSymbol const &sym) -> TypeId;

}

/// One atom of a comp generic's constraint: a part between its
/// top-level "and"s ("n > 0_uz" and "n < 8_uz" of "cmp n: USize
/// and n > 0_uz and n < 8_uz"). Each is checked, reported and
/// compared on its own.
SPP_EXP_CLS struct spp::analyse::scopes::CompConstraintAtom {
  /// The atom as written, for an error to name. Part of the
  /// template's declaration, which outlives every use.
  ExpressionAst const *Written = nullptr;

  /// Its identity, keyed where the parameter is declared: what
  /// a use substitutes its arguments into and folds.
  CompId Id = nullptr;
};

/// A function's pack ("..xs: Ts"): a list of values, one per argument a call passes, that is not itself a value
/// (pack-design.md D1); or a template's comp pack ("cmp ..ns: Bool"), which is not either ("(..ns)" is its tuple; D5
/// superseded 2026-11-05). Held by its parameter's symbol.
SPP_EXP_CLS struct spp::analyse::scopes::PackInfo {
  /// The type the pack declares for each element, with its convention ("&Ts" for "..xs: &Ts", "S32" for
  /// "..xs: S32"): what "xs.N" is in a template.
  Shared<TypeAst> Element;

  /// Whether its length is unknown where it is read: a template's, whose spreads are resolved per length. An
  /// instance's is closed, a list of the call's elements.
  bool Open = true;

  /// A closed pack's elements: the parameters an instance has in its place ("xs#0", "xs#1", ...), one per element, in
  /// order. "..xs" is them, and "xs.N" the Nth. Empty while open.
  Vec<Shared<IdentifierAst>> Elements;
};

/// A variable symbol is used extremely often, for class fields,
/// constants, parameters, variables, captures, etc etc. It has
/// a host of flags for fine-tuning usage.
SPP_EXP_CLS struct spp::analyse::scopes::VariableSymbol final : Symbol {
  SPP_GCC_VTABLE_FIX

  /// The name of the symbol as the identifier ast, used for
  /// matching on a "get symbol" operation.
  Shared<IdentifierAst> Name;

  /// The type that this variable is. This is always provided
  /// on declaration of a variable, so should never be nullptr
  /// or even deferred.
  Shared<TypeAst> Type;

  /// Have what declares this work "Type" out, if it has not and can now: an
  /// attribute's class, a constant's statement, or a comp parameter's
  /// declaration (which gives its "Pack" too). What reads "Type" itself
  /// asks first; "TypeRefIn" does.
  auto AskType() const -> void;

  /// "Type" resolved where "scope" reads it ("TypeRef::Of");
  /// empty while there is no type.
  SPP_ATTR_NODISCARD auto TypeRefIn(Scope const &scope) const -> TypeRef;

  /// The scope that this symbol was defined in (this will happen
  /// to be the scope that the symbol resides in, which is not
  /// always the case for type symbols).
  Scope *ScopeDefinedIn;

  /// The kind of variable symbol, such as a comptime constant,
  /// a capture, a flow types narrower, etc.
  VariableKind Kind;

  /// On a comp generic parameter, its own identity: non-zero, unique to its declaration and kept by every copy of the
  /// symbol (the name alone is shared by every parameter spelled the same). Zero on anything else.
  std::uint64_t OwnParamId = 0;

  /// On a binding, the identity of the parameter it binds, so a lookup finds the binding of one particular parameter
  /// rather than of whatever shares its name. Zero on anything else.
  std::uint64_t BindsParamId = 0;

  /// The parameter this symbol is or binds: "OwnParamId" on a parameter, "BindsParamId" on a binding, zero for
  /// neither. The one way to ask; the two fields are only set.
  SPP_ATTR_NODISCARD auto ParamId() const -> std::uint64_t {
    return OwnParamId != 0 ? OwnParamId : BindsParamId;
  }

  /// Whether this symbol names a variadic comp generic parameter
  /// like "..n", or binds one. Its type is one element's ("Bool"
  /// for "..n: Bool"), so this is what says it holds a tuple.
  bool IsVariadic = false;

  /// For a function's variadic parameter, what its pack is: a whole use of it is no value ("PackInfo").
  Opt<PackInfo> Pack;

  /// The generic parameter this symbol is, or binds: what declares its type
  /// and constraint. Null for anything else.
  GenericParameterAst *Param = nullptr;

  /// The constraint's atoms of the parameter this symbol is or binds, worked
  /// out if they are not yet: what an argument is checked against, and what a
  /// generic using the parameter knows of it. Empty for none.
  SPP_ATTR_NODISCARD auto Constraints() const -> Vec<CompConstraintAtom> const&;

  /// Whether the symbol is mutable, ie can the variable it
  /// represents be re-assigned a new value.
  bool IsMutable = false;

  /// For a "use" import, the symbol it names (its target). This
  /// is nullptr for anything not imported, and for an import
  /// before stage 3 - whose kind is "Import" until then.
  Shared<VariableSymbol> AliasSymbol;

  /// A view ("regions::IsView", its kind "FlowNarrowing"): a name for
  /// a part of another value, owning nothing. "ViewRoot" is the value
  /// and "ViewSteps" the path to the part: field names, and a variant
  /// member's step ("type_members::VariantMemberStep") where it is
  /// known to hold that member. A subject narrowed by a pattern is a
  /// view of it, held as the member ("o.<Some[T]>"); an "is" binding
  /// is a view of the place it was read off. A place rooted at a view
  /// is that place in its owner ("regions::PlaceOf"), so reading or
  /// moving through one reads or moves the owner's part. A pattern's
  /// binding records its place here before an "is" makes it a view.
  VariableSymbol *ViewRoot = nullptr;
  Vec<spp::utils::InternedId> ViewSteps;

  /// There is a unique cases with functional types; if we constrain
  /// a generic F to FunMov, and then supply a FunRef, the "f: F"
  /// would get called with the convention based on the actual type.
  /// To enforce consistency of memory rules, we call it with the
  /// constraint type, so whether FunMov/Mut/Ref is passed in, it
  /// always uses the FunMov technique and memory analysis.
  Shared<const TypeAst> IndirectFnType;

  /// The visibility of a symbol no visibility-enabled ast declares (a generic
  /// argument or parameter is public, a local private). Read through
  /// "GetVisibility".
  Visibility VisibilityFallback;

  /// The declaration whose visibility this is, read through rather than copied:
  /// its annotations set it once stage 2 is done, after the symbol is made. A
  /// function's mock reads its latest overload's ("FunctionPrototypeAst"), which
  /// the next overload's visibility is checked against.
  VisibilityAst const *VisibilityFrom = nullptr;

  /// The visibility: its declaration's ("VisibilityFrom"), else "VisibilityFallback". What an extension block declares
  /// overrides a member of its super class, so has that one's.
  SPP_ATTR_NODISCARD auto GetVisibility() const -> Visibility;

  /// The memory info for this variable, unique per symbol and
  /// used extensively in stage 8 memory analysis. Holds all move,
  /// initialization-stage, branch-inconsistencies, etc.
  Unique<utils::memory_state::MemoryInfo> MemInfo;

  /// The LLVM symbol information used during stage 10 and 11 of
  /// the compilation pipeline. Currently, tracks the "alloca".
  Shared<codegen::LlvmVarSymbolInfo> LlvmInfo;

  /// The compile-time value: a constant's (folded) value, a bound
  /// comp generic's argument, or a local's value while a comp-time
  /// call runs. Null when there is none, as for an unbound comp
  /// generic. Shared with the symbol's copies (an instantiation's
  /// scope copies every symbol, and cloning each value, a function
  /// mock's initialiser most often, was 1.25% of a compile): replace
  /// it freely, but change it in place only through
  /// "OwnCompTimeValue".
  Shared<ExpressionAst> CompTimeValue;

  /// "CompTimeValue", made this symbol's own first if a copy shares it, to change in place (a comp-time object's
  /// field written, a constant evaluated).
  auto OwnCompTimeValue() -> ExpressionAst*;

  /// A bound comp generic's value as its identity ("Scope::CompIdOf"), keyed once where the argument was written, as a
  /// type binding's link is resolved there: a chain of bindings to other generics already followed to its end (a value,
  /// or the parameter still unbound). What reading the binding answers, with no lookup and no scope. Null for anything
  /// else, and for a value naming a constant that cannot be read yet ("IsReadableCompId"), which is keyed where read.
  CompId BoundCompId = nullptr;

  /// The statement declaring this constant, which a fold reading it before stage 7 has reached it analyses first
  /// ("CmpStatementAst::AnalyseAhead"). Null for anything else, and for a copy made per instantiation, whose value is
  /// read through its template's.
  CmpStatementAst *Stmt = nullptr;

  VariableSymbol(
    Shared<IdentifierAst> name,
    Shared<TypeAst> type,
    Scope *ScopeDefinedIn,
    VariableKind kind,
    bool is_mutable = false,
    Visibility visibility = Visibility::kPrivate);

  VariableSymbol(VariableSymbol const &that);
  ~VariableSymbol() override;

  /// A variable symbol must be deep copied, as it contains
  /// lots of mutable state that we don't want to be shared,
  /// especially as the analysis is what mutates it (stages
  /// 7, 8, 11 in particular).
  SPP_ATTR_NODISCARD auto NeedsDeepCopy() const -> bool override;

  /// Get the fully qualified name of a variable by moving
  /// through ancestors - applicable to constants etc.
  SPP_ATTR_NODISCARD auto FqName() const -> Shared<ExpressionAst>;

  /// The value a comp generic was bound to: its compile-time
  /// value, for a bound one only. Null for anything else,
  /// including a comp generic that is still unbound.
  SPP_ATTR_NODISCARD auto BoundCompVal() const -> ExpressionAst*;

  /// The comp generic at the end of this one's chain of bindings to other comp generics, off the binding's own
  /// identity ("BoundCompId"), as "TypeSymbol::AsBound" follows a type binding's link: the parameter it is bound to
  /// when that is still unbound, else itself (whose value, "BoundCompVal", is the answer). No scope is read: the chain
  /// was followed once, where the argument was written.
  SPP_ATTR_NODISCARD auto AsBound() const -> VariableSymbol const*;

  /// Whether this is a comp generic, bound or not.
  SPP_ATTR_NODISCARD auto IsGn() const -> bool;

  /// Whether this is a binding of a comp generic: a value, a pack's tuple,
  /// or another parameter ("BoundCompVal"). "TypeSymbol::IsBound" for types.
  SPP_ATTR_NODISCARD auto IsBound() const -> bool;

  /// Whether this has no runtime storage of its own: a "cmp"
  /// constant, a function's mock constant, or a comp generic.
  SPP_ATTR_NODISCARD auto IsCompTime() const -> bool;

  /// Whether this holds a borrow: bound to one ("&val" in a
  /// pattern, a borrowed value destructured), or declared as one
  /// ("x: &T"). What it points at belongs to someone else, so it
  /// owns nothing, and nothing is moved or destroyed through it.
  SPP_ATTR_NODISCARD auto IsBorrow() const -> bool;

  /// What a "use" names, followed through each "use" in turn
  /// ("AliasSymbol"), stopping on one it comes back to: the
  /// constant or function at the end, or an import still waiting
  /// for its target. Anything not imported is itself. The twin of
  /// "TypeSymbol::UseTarget".
  SPP_ATTR_NODISCARD auto UseTarget() const -> VariableSymbol*;

  /// Whether this names something brought in by a "use" rather
  /// than declared here: an import still waiting for its target,
  /// or one that has found it. A declaration may shadow an import,
  /// but importing a name twice is a redefinition.
  SPP_ATTR_NODISCARD auto IsImport() const -> bool;
};

/// All required information about aliases - how it was
/// written, how it resolved, generic information scopes, etc.
/// Aliases aren't "new types", they are transparent secondary
/// names for already existing types, so the genuine type is
/// the "Resolved" type
SPP_EXP_CLS struct spp::analyse::scopes::AliasInfo {
  /// The target as it was written, before any alias in the
  /// chain has been followed.
  Shared<TypeAst> Written;

  /// The resolved type that came out of the core alias
  /// analyser.
  Shared<TypeAst> Resolved;

  /// The parameters the alias declares itself: the "T" of
  /// "type MyVec[T] = Vec[T]".
  Shared<GenericParameterGroupAst> Params;

  /// The scope its target is written in, where every reader reads it ("TypeSymbol::AliasTarget",
  /// "TypeSymbol::AliasTargetId"): the statement's own scope, which declares its parameters, or for a copy made per
  /// instantiation of a generic block ("MakeSupInstance"), that instantiation's scope.
  Scope *WrittenIn = nullptr;

  /// Whether a "use" statement produced this alias; generics
  /// propagate differently along such a link.
  bool IsFromUseStmt = false;

  /// Whether the "Params" was adopted from the target rather
  /// then written on the alias itself (like being carried
  /// through from a "use" statement). This modified how generic
  /// and constraint resolution is performed, scope-wise.
  bool IsParamsFromTarget = false;

  /// The statement this describes, for diagnostics.
  TypeStatementAst *Stmt = nullptr;

  /// "TypeSymbol::AliasTargetId"'s target keyed again where its stamp had an unresolved part, once that keys resolved,
  /// with the "Resolved" and "WrittenIn" it was keyed from (held, so a reassigned or copied description misses).
  struct KeyedTarget {
    Shared<TypeAst> From;
    Scope const *In = nullptr;
    TypeId Target = nullptr;
  };
  mutable KeyedTarget _Keyed;
};

SPP_EXP_CLS struct spp::analyse::scopes::TypeSymbol final : Symbol {
  SPP_GCC_VTABLE_FIX

  /// The name of the type symbol, provided from the type it
  /// represents.
  Shared<TypeIdentifierAst> Name;

  /// The class prototype that this symbol is for, bound when
  /// the class is analysed.
  ClassPrototypeAst *Type;

  /// The scope representing the type. This scope's "LinkedTypeSymbol" is
  /// this symbol. Simple 2-way pointer link.
  Scope *LinkedScope;

  /// The scope that this symbol was defined in, almost never the
  /// "LinkedScope". If "Vec[U]" is created, "U" will be in the
  /// "ScopeDefinedIn" scope, and no-where else, so track it.
  Scope *ScopeDefinedIn;

  /// The kind of type symbol: a class, an alias, "Self", a
  /// generic parameter or argument, or a function / closure mock.
  TypeKind Kind;

  /// Whether this symbol names a variadic generic parameter
  /// like "..Ts" or not. Required for monomorphisation and
  /// overload management.
  bool IsVariadic = false;

  /// Whether this symbol names a concrete type all the way down;
  /// are all the generic arguments concrete etc.
  bool IsConcrete = true;

  /// "marker_sups::HoldsNoValueOfItsArgs", worked out once for a class or template: its sups are attached before it is
  /// first asked, and do not change after. Not copied with the symbol.
  Opt<bool> HoldsNoValueOfArgs;

  /// "IsCopyable", with what it was worked out over: its linked scope and that scope's sup scopes.
  /// Kept only once settled (its sups attached, and every attribute's answer settled too: "_IsCopyable"), and reused
  /// only while both are the same (a cached answer is checked against its inputs, not a generation;
  /// "spp-perf-hot-path"). Not copied with the symbol.
  struct CopyableAnswer {
    Scope const *Over = nullptr;
    /// The "GetSupScopes" answer it was read off ("SupScopeList::Token"): the same token, the same super scopes.
    Shared<void const> Sups;
    bool Copyable = false;
  };
  mutable Opt<CopyableAnswer> CopyableCache;

  /// On a generic type parameter, its own identity: non-zero, unique to its declaration and kept by every copy of the
  /// symbol (the name alone is shared by every parameter spelled the same). Zero on anything else.
  std::uint64_t OwnParamId = 0;

  /// On a binding, the identity of the parameter it binds, so a lookup finds the binding of one particular parameter
  /// rather than of whatever shares its name. Zero on anything else.
  std::uint64_t BindsParamId = 0;

  /// The parameter this symbol is or binds: "OwnParamId" on a parameter, "BindsParamId" on a binding, zero for
  /// neither. The one way to ask; the two fields are only set.
  SPP_ATTR_NODISCARD auto ParamId() const -> std::uint64_t {
    return OwnParamId != 0 ? OwnParamId : BindsParamId;
  }

  /// For an instantiation, the template it instantiates, and its
  /// identity ("Scope::InstanceIdOf") it is filed under in the
  /// template's "Instances". Spelling does not identify an
  /// instantiation: "Box[T]" over two different "T"s is two types,
  /// and "Vec[S32]" or "S32 or Bool" however it is written is one.
  TypeSymbol *InstanceOf = nullptr;
  TypeId Id = nullptr;

  /// For a template, its instantiations by identity, in the compile's store
  /// ("InstanceStore::Of"). Not copied with the symbol.
  InstanceList<ClsInstance> *Instances = nullptr;

  /// For a generic symbol, the constraints that are used on that
  /// generic, so they can be re-pulled for inference validation.
  /// As written, until "Param" (the parameter that declares them)
  /// resolves them: read through "Constraints", which asks it to.
  Vec<Shared<TypeAst>> TypeConstraints;
  GenericParameterAst *Param = nullptr;
  SPP_ATTR_NODISCARD auto Constraints() const -> Vec<Shared<TypeAst>> const&;

  /// A binding's identity, keyed once where it was made, as a comp binding's
  /// is ("VariableSymbol::BoundCompId"): a pack's list, "Self", or what it
  /// links to, a chain of bindings followed to its end. What reading the
  /// binding answers ("Scope::TypeIdOfSymbol"), with no lookup. The only
  /// record of a binding that links nothing: a pack's (keyed as its list,
  /// spliced wherever it is named, "KeyBinding") and "Self"'s. Null for
  /// anything else, and for a binding whose key does not resolve yet, which is
  /// keyed where it is read; cleared by a new link ("LinkTo", "BindTo").
  TypeId BoundTypeId = nullptr;

  /// There is sometimes a case where we want to derive information
  /// off of another symbol, such as a generic base might be copyable
  /// so any instantiation also needs to be.
  Shared<TypeSymbol> DerivesFromSymbol;

  /// The visibility of a type symbol no visibility-enabled ast declares, as for
  /// a variable symbol (a generic argument or parameter is public). Read
  /// through "GetVisibility".
  Visibility VisibilityFallback;

  /// The declaration whose visibility this is, read through rather than copied, as for a variable symbol: a class's,
  /// an alias's. An instance has none of its own, and is its template's.
  VisibilityAst const *VisibilityFrom = nullptr;

  /// The visibility: its declaration's, else its template's for an instance ("InstanceOf"), else "VisibilityFallback".
  /// What an extension block declares has its super class's, as a "VariableSymbol" does.
  SPP_ATTR_NODISCARD auto GetVisibility() const -> Visibility;

  /// How a binding holds what it is bound to: the convention its
  /// argument was written with ("T=&Str" holds "Str" by "&");
  /// "MOV" for none, and for anything that is not a binding.
  ConventionTag Convention = ConventionTag::MOV;

  /// The LLVM metadata for this type, used during stage 10 and 11
  /// of the compilation pipeline. Currently, tracks the LLVM type
  /// and the field index map for S++ layout convention.
  Shared<LlvmTypeSymbolInfo> LlvmInfo;

  /// Set when this symbol names an alias rather than a class. It
  /// contains all the alias information required.
  Shared<AliasInfo> Alias;

  /// What was written on this type itself (not inherited: "IsZeroType" and the others follow "DerivesFromSymbol").
  /// One struct, so a copy or a binding takes all of them.
  struct TypeMarkers {
    /// On a closure's mock, whether its captures let it be copied. Any other
    /// type's "Copy" is read from its "sup" blocks ("IsCopyable").
    bool Copyable = false;

    /// Marked "!zero_type".
    bool ZeroType = false;

    /// Marked "!must_use": a value of it is never discarded.
    bool MustUse = false;

    /// Marked "!thread_hazard".
    bool ThreadHazard = false;

    /// Marked "!smart_pointer" (on the template).
    bool SmartPointer = false;

    /// The convention a "!conv" or "!ffi" annotation gave the class: how its fields are laid out. Null for the
    /// default ("spp"); read it through "codegen::AbiOf".
    Abi const *DeclaredAbi = nullptr;

    /// Marked "!ffi(transparent=true)": C sees a value of it as its one field, not as a struct holding it.
    bool Transparent = false;
  } Markers;

  /// The cached fully qualified name of this symbol. This is an
  /// expensive operation given how often it's used, so we can
  /// cache it until a cache generation bump occurs.
  mutable Shared<TypeAst> _CachedFqName;
  mutable std::uint64_t _CachedFqNameGen = 0;

  /// The symbol's mangled name ("codegen::mangle::MangleTypeName"), worked out again only when a type structure (or
  /// the scope tree, whose bump moves it too) has changed since: a function's name mangles each of its types, so the
  /// same few are mangled over and over. Cleared with "_CachedFqName"; generations start at 1, so 0 is "none".
  mutable Str _CachedMangledName;
  mutable std::uint64_t _CachedMangledNameGen = 0;

  /// "GnSelfId" for a symbol that is no instantiation, once it keys resolved: read for every attach and match of its
  /// blocks. Not copied (a copy is made anew).
  mutable TypeId _GnSelfId = nullptr;

  /// The order this symbol was made in, among all type symbols (a copy is made anew). With its name it orders the
  /// symbols in a key ("StableKeyLess") by things fixed when the symbol is made, where its address is not
  /// reproducible and its qualified name changes when a scope is re-parented.
  std::uint64_t Serial;

  TypeSymbol(
    Shared<TypeIdentifierAst> name,
    ClassPrototypeAst *type,
    Scope *scope,
    Scope *scope_defined_in,
    TypeKind kind,
    Visibility visibility = Visibility::kPrivate,
    ConventionTag convention = ConventionTag::MOV,
    Vec<Shared<TypeAst>> const &generic_constraints = {});

  TypeSymbol(TypeSymbol const &that);

  /// Whether this is a generic type parameter, bound or not.
  SPP_ATTR_NODISCARD auto IsGn() const -> bool;

  /// Whether this is a binding of a generic type parameter, whichever way it
  /// holds what it binds: a link to a symbol (a type, or another parameter),
  /// or an identity with nothing to link to ("BoundTypeId": "Self", or a
  /// pack's list). The one way to ask; the fields are only set.
  /// "VariableSymbol::IsBound" for comp generics.
  SPP_ATTR_NODISCARD auto IsBound() const -> bool;

  /// Whether this is a binding to "Self" itself, linking nothing, left for
  /// what pins it ("Rhs=Self"); one linking to a "Self" stand-in is not.
  SPP_ATTR_NODISCARD auto IsBoundToSelf() const -> bool;

  /// Whether this is a compiler-generated "$" mock class: a
  /// function's or a closure's.
  SPP_ATTR_NODISCARD auto IsMock() const -> bool;

  /// Whether this names something brought in by a "use" rather
  /// than declared here (an alias made from a "use" statement).
  SPP_ATTR_NODISCARD auto IsImport() const -> bool;

  /// Whether this stands for "Self": a class / "sup" block / alias
  /// "Self", or the generic argument an instantiation registers when
  /// overload resolution pins "Self" to the receiver - which is also
  /// a generic argument, so has that kind, but is named "Self".
  SPP_ATTR_NODISCARD auto IsSelf() const -> bool;

  /// Whether this is a generic class template itself ("Vec"), not an
  /// instance of one nor an alias: never a type on its own, only what
  /// an instance is made from. Something that resolves to one before
  /// its instance is made has not resolved yet.
  SPP_ATTR_NODISCARD auto IsBareTemplate() const -> bool;

  /// Whether a generic argument can be bound to this ("BindTo"): a
  /// type made under its own name - not an alias, and concrete or an
  /// instance (open or closed) of a template, not a template still
  /// waiting on its instance.
  SPP_ATTR_NODISCARD auto IsBindTarget() const -> bool {
    return Alias == nullptr and (IsConcrete or InstanceOf != nullptr);
  }

  ~TypeSymbol() override;

  /// Only if this is an alias symbol do we want to do the
  /// deep copy, because of the rewrite per instantiation.
  /// Like with "type T = ,,," becomes "type T = Str" etc.
  SPP_ATTR_NODISCARD auto NeedsDeepCopy() const -> bool override;

  /// Whether a value of this type is copied rather than moved: "Copy" is
  /// superimposed over it directly (never taken from a super class), and every
  /// attribute it has is copyable.
  SPP_ATTR_NODISCARD auto IsCopyable() const -> bool;

  /// Whether this symbol is directly zero-type, or it has
  /// inherited zero-typedness from the derives-from symbol.
  SPP_ATTR_NODISCARD auto IsZeroType() const -> bool;

  /// Whether this symbol is directly must-use, or it has inherited
  /// it from the derives-from symbol.
  SPP_ATTR_NODISCARD auto IsMustUse() const -> bool;

  /// This is more complex. If this type is a direct thread
  /// hazard, it inherits a thread-hazardous property, or any
  /// of its fields are a type hazard - then this symbol is a
  /// thread hazard type. Opposite: thread safe.
  SPP_ATTR_NODISCARD auto IsThreadSafe() const -> bool;

  /// Whether a value of this type can hold a borrow: only closures (and other
  /// function values), generators and futures can, so whether it is or holds
  /// one, through generic arguments or attributes. An unbound generic or an
  /// unresolved type answers yes, as either could be one.
  SPP_ATTR_NODISCARD auto CanHoldBorrows() const -> bool;

  /// The symbol the scope this one links belongs to via
  /// "LinkedScope->LinkedTypeSymbol": a class for itself,
  /// the class a binding or "Self" stands for, an alias's
  /// target. Itself where it links none.
  SPP_ATTR_NODISCARD auto LinkedSymbol() const -> TypeSymbol*;

  /// The generic parameters a name of this symbol takes: an alias's own ("AliasInfo::Params"), else its class's. Null
  /// for neither (a generic, a symbol with no prototype).
  SPP_ATTR_NODISCARD auto GnParams() const -> GenericParameterGroupAst*;

  /// The identity of a class's first generic parameter, 0 for a
  /// class with none, and for what is no class.
  SPP_ATTR_NODISCARD auto FirstGnParamId() const -> std::uint64_t;

  /// What this symbol stands for: a binding, a parameter or "Self" followed through the scopes it links
  /// ("LinkedSymbol") to the symbol it names; anything else is itself. Stops where the walk comes back round ("Self"
  /// stand-ins naming each other).
  SPP_ATTR_NODISCARD auto AsBound() const -> TypeSymbol*;

  /// Link an alias to the type it stands for: the same type under
  /// another name, so it shares that type's class, scope and lowered
  /// form, and derives from it.
  auto LinkTo(TypeSymbol const &target) -> void;

  /// Bind a generic argument to the type it is bound to: a parameter
  /// standing for that type, so it reads its class, scope,
  /// copyability, zero size and constraints, and keeps its own name
  /// and lowered form.
  auto BindTo(TypeSymbol const &target) -> void;

  /// What this symbol stands for once aliases are looked through:
  /// the symbol an alias's recorded target resolves to, followed
  /// until it is no alias. The one rule every alias reader uses: the
  /// target is read where it is written ("AliasInfo::WrittenIn"),
  /// else in the scope the alias links, else in "scope". Made where
  /// it is not yet ("TypeRef::Of"), unless "make" is false (a
  /// reader that runs while keying, which makes nothing). An alias
  /// not resolved yet, or anything else, is itself.
  SPP_ATTR_NODISCARD auto AliasTarget(Scope const &scope, bool make = true) const -> TypeSymbol*;

  /// What this alias stands for, by identity: its target as recorded
  /// when its statement was resolved, or before then (an alias
  /// instantiated by an earlier declaration) its target
  /// keyed where it is written. In the alias's own parameters' terms,
  /// unless "args" (an instantiation's argument list,
  /// "Scope::ArgsIdOf") binds them: what that instantiation stands
  /// for ("Res[T=S32, E=Str]" is "Pass[S32] or Fail[Str]"). Null for
  /// no alias, or a target that does not resolve.
  SPP_ATTR_NODISCARD auto AliasTargetId(TypeId args = nullptr) const -> TypeId;

  /// What a "use" names, followed through each "use" in turn:
  /// the template (or "type" alias) at the end, whose parameters
  /// the "use" declares again under the same names. Anything
  /// that is not a "use" is itself.
  SPP_ATTR_NODISCARD auto UseTarget() const -> TypeSymbol*;

  /// The template an instance of this name is keyed under, made
  /// from and stamped with: for a "use" of a class, that class
  /// ("UseTarget"), so the instance is the class's whichever name
  /// reached it; anything else, a "use" of a "type" alias
  /// included (aliases are keyed as themselves), itself.
  SPP_ATTR_NODISCARD auto InstanceTemplate() const -> TypeSymbol*;

  /// The convention a type naming this symbol is held under:
  /// the one "written" with it, else a binding's own ("T"
  /// bound to "&mut Str" is held as "&mut Str"), else by value.
  SPP_ATTR_NODISCARD auto HeldConvention(
    Opt<TypeAst const&> written = Nullopt) const -> ConventionTag;

  /// Discard this symbol's cached fully qualified name. Needed
  /// when the "LinkedScope" is re-pointed after the symbol has
  /// been built, which changes the chain the name is read off
  /// without moving any scope in the tree.
  auto InvalidateFqNameCache() const -> void;

  /// Qualify this type name with the scope it belongs too,
  /// produces a fully namespaced type name, subject to some
  /// generic, alias, and $Type rules. There is a rare occasion
  /// where we don't want to qualify the $Types, so we have a
  /// flag for it.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto FqName(
    bool ignore_dollar = false) const -> Shared<TypeAst>;

  /// "TypeArgRef" for a comp argument: its identity, read off the
  /// instantiation's (no ast built); null if there is none. Read a
  /// value off it with "CompKey::AsInt"/"AsBool", or "U64Of" for a
  /// count.
  SPP_ATTR_NODISCARD auto CompArgId(Str const &name) const -> CompId;

  /// The type an instantiation's type argument "name" is (convention, "Self" and all), read off the identity of the
  /// instantiation this stands for (an alias's target, a binding's bound type, "Self"'s class), in the instantiation's
  /// scope (no ast built); no type if there is none. Name it with "TypeRef::AstIn" where syntax or a message needs it.
  SPP_ATTR_NODISCARD auto TypeArgRef(Str const &name) const -> TypeRef;

  /// Every type argument of that instantiation, in order (a type
  /// pack's list as its elements, so a tuple's are its elements),
  /// each as "TypeArgRef" reads one: off the identity, in the
  /// instantiation's scope, no ast built. Name one with
  /// "TypeRef::AstIn" where syntax needs it.
  SPP_ATTR_NODISCARD auto TypeArgRefs() const -> Vec<TypeRef>;

  /// This type as a pattern: a template (named as written,
  /// "Vec") over its own parameters ("Vec[T=T]"), and any
  /// other type as its own name. What "Self" means inside
  /// a template, and what the sup blocks written over it
  /// are matched against.
  SPP_ATTR_NODISCARD auto GnSelfName() const -> Shared<TypeAst>;

  /// "GnSelfName" by identity, read where the type is declared
  /// (as the symbol, for a name that does not key). Null for a
  /// type declared nowhere.
  SPP_ATTR_NODISCARD auto GnSelfId() const -> TypeId;

private:
  /// "IsCopyable", clearing "settled" when the answer can still change: a generic parameter's (bound per scope), or
  /// one read before its sups, or an attribute's, are attached.
  SPP_ATTR_NODISCARD auto _IsCopyable(bool &settled) const -> bool;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::analyse::scopes::Symbol)

SPP_GCC_VTABLE_FIX_IMPL(spp::analyse::scopes::NamespaceSymbol)

SPP_GCC_VTABLE_FIX_IMPL(spp::analyse::scopes::VariableSymbol)

SPP_GCC_VTABLE_FIX_IMPL(spp::analyse::scopes::TypeSymbol)
