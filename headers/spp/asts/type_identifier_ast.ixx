module;
#include <spp/macros.hpp>

export module spp.asts.type_identifier_ast;
import spp.analyse.scopes.type_key;
import spp.asts.ast_kind;
import spp.asts.type_ast;
import spp.codegen.llvm_ctx;
import spp.utils.interner;
import spp.utils.types;
import llvm;
import std;

use_common(TypeIdentifierAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct ConventionAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::analyse::utils::generic_inference, struct Evidence);
use(spp::asts, struct IdentifierAst);
use(spp::asts::meta, enum class TypeDepth);

/// A type expression represented by a single type name; the
/// type analogue of the expression IdentifierAst.
SPP_EXP_CLS struct spp::asts::TypeIdentifierAst final : TypeAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(TypeIdentifierAst);

  /// "Clone" with the ast and its count in one allocation.
  SPP_ATTR_NODISCARD auto CloneShared() const -> Shared<Ast> override;

  /// The name of the type, such as "Str" or "Vec" (its arguments are "GnArgGroup"). Fixed once made: "NameId" is
  /// its interning.
  const Str Name;

  /// The generic arguments used to instantiate the type.
  Unique<GenericArgumentGroupAst> GnArgGroup;

  /// Create a TypeIdentifierAst from an IdentifierAst, using
  /// the identifier's internal string.
  static auto FromIdentifier(
    IdentifierAst const &identifier) -> Shared<TypeIdentifierAst>;

  /// Create a TypeIdentifierAst from a raw string. No parsing
  /// is done, so generics cannot be included in the string;
  /// use "ParserSpp" with the "INJECT_CODE" macro for that.
  static auto FromString(Str const &identifier) -> Shared<TypeIdentifierAst>;

  explicit TypeIdentifierAst(
    std::size_t pos,
    Str &&name,
    decltype(GnArgGroup) generic_arg_group);

  /// For a copy: "name_id" is "name" interned already.
  TypeIdentifierAst(
    std::size_t pos,
    Str &&name,
    utils::InternedId name_id,
    decltype(GnArgGroup) generic_arg_group);

  /// "Name" interned: what a symbol table keys the type by.
  SPP_ATTR_NODISCARD SPP_ATTR_ALWAYS_INLINE auto NameId() const noexcept -> utils::InternedId { return _NameId; }

  ~TypeIdentifierAst() override;

  auto operator<=>(const TypeIdentifierAst &that) const -> Ordering;
  auto operator==(const TypeIdentifierAst &that) const -> bool;

  SPP_ATTR_NODISCARD auto EqualsTypeIdentifier(
    TypeIdentifierAst const &other) const -> Ordering override;

  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm,
    CompilerMetaData &meta) -> void override;

  SPP_ATTR_NODISCARD auto IsNeverType() const noexcept
    -> bool override;

  SPP_ATTR_NODISCARD auto IsSelfType() const noexcept
    -> bool override;

  auto NsPartsInto(
    Vec<IdentifierAst const*> &out) const -> void override;

  auto TypePartsInto(
    Vec<TypeIdentifierAst const*> &out) const -> void override;

  SPP_ATTR_NODISCARD auto LastTypePart() const
    -> TypeIdentifierAst const* override;

  SPP_ATTR_NODISCARD auto LastTypePart()
    -> TypeIdentifierAst* override;

  SPP_ATTR_NODISCARD auto WithoutGns() const -> Shared<TypeAst> override;

  /// Record the template (or alias) this name's head names wherever it is read;
  /// see "_StampedTemplateId".
  auto StampTemplateId(
    const analyse::scopes::TypeId id) const noexcept -> void {
    _StampedTemplateId = id;
  }

  SPP_ATTR_NODISCARD auto IsCompilerGeneratedType() const -> bool override;

  SPP_ATTR_NODISCARD auto IsTypeIdentifier() const noexcept -> bool override;

  auto AnkerlHash() const -> std::size_t override;

  SPP_ATTR_NODISCARD auto ToView() const -> StrView;

  /// Forget that this type was written in source. A type made
  /// by substituting a generic argument is a clone of whatever
  /// the caller named, so it carries the caller's flag;
  /// analysed inside the template's module it then reads as an
  /// access written there, and a caller's own private type is
  /// reported illegal from inside std. Only what someone
  /// actually typed at a site is an access by that site.
  auto ClearSourceWritten() -> void;

  auto MarkSourceWritten() -> void;

  /// Mark this name as written where a type pack ("Ts") may be named on its own: a generic argument ("Tup[Ts]") or a
  /// variadic parameter's element type ("..xs: Ts"). Anywhere else a type pack is "not a type" (E124, D2).
  auto MarkPackPosition() -> void;

  /// Mark this name as the "!" type, which "TypeEq" treats as
  /// fitting any type. Set on the std "Never" class's own
  /// name, on "!" and on an alias of either, so every
  /// qualified reference built from those names carries it.
  auto MarkNeverType() -> void;

  /// Infer this type's arguments, at its next analysis, from what a
  /// use site knows besides the written ones ("Evidence"): an object
  /// initializer's attributes ("Box(val=1)" is a "Box[S32]"), a
  /// destructure's subject ("let Box(v) = b"). Handed to this name
  /// alone, so no other type analysed on the way infers from it.
  auto InferFrom(
    analyse::utils::generic_inference::Evidence &&evidence) -> void;

  /// Forget what a compile kept, as one starts: the instances
  /// checked ("ArgsChecked"), whose identities are the old
  /// compile's.
  static auto ClearCompileState() -> void;

private:
  /// Copy what a clone keeps beyond its constructor's arguments.
  auto _CopyStateTo(TypeIdentifierAst &t) const -> void;

  /// Check this written name can be named where "sm" is: a type
  /// declared in a "sup" block by the type-level rule, anything
  /// else by the module-level one.
  auto _CheckVisibility(
    TypeSymbol const &type_sym, ScopeManager &sm, CompilerMetaData &meta) const
    -> void;

  /// What "InferFrom" was given, consumed by the next analysis.
  Unique<analyse::utils::generic_inference::Evidence> _Evidence;

  std::size_t _Pos;

  utils::InternedId _NameId;

  bool _IsNeverType;

  bool _IsSelfType;

  /// How far analysis has got with this name.
  enum class State {
    kNew,      // not resolved, or not all of it could be yet
    kResolved, // what it is, and its instance, are recorded
    kChecked   // that it is allowed was asked too ("_Check")
  };

  /// It is resolved once and checked once, often apart: a
  /// signature's types say what they are before what they name can
  /// be checked. Not cloned: a clone resolves afresh.
  State _State = State::kNew;

  bool _IsSourceWritten;

  bool _IsPackPosition = false;

  /// "ToView"'s spelling with the arguments, kept once analysed.
  mutable Str _CachedStringification;

  /// The symbol the name's head resolved to (a template, alias or generic), kept for the checks a later analysis makes
  /// without resolving again ("_Check"). Not cloned: a clone resolves afresh.
  TypeSymbol *_ResolvedSym = nullptr;

  /// Analyse the (named) generic arguments: abstract types allowed, as naming one produces no value of it, and borrows
  /// too under a type that holds no value of its arguments ("names_only").
  auto _AnalyseArgs(GenericArgumentGroupAst &args, bool names_only,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Whether "type_sym" holds no value of the arguments written here, so a borrow among them is not stored ("Gen",
  /// "FunRef"). Only asked once the sups are attached, and only when a borrow may be written in them.
  auto _NamesOnly(TypeSymbol &type_sym, ScopeManager &sm,
    CompilerMetaData &meta) const -> bool;

  /// What a name resolved before it was to be checked has left: a
  /// pack or a borrow where there can be none, the nested arguments'
  /// own checks, and its arguments against their parameters. Once,
  /// at "TypeDepth::kCheck"; nothing is resolved again.
  auto _Check(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A borrow written as a generic argument of a type that stores
  /// its arguments (E2).
  auto _CheckBorrowedArgs(Scope const &scope, TypeSymbol &tmpl,
    CompilerMetaData const &meta) const -> void;

  /// A type pack named where a type is wanted ("_TypePack").
  auto _CheckTypePack(CompilerMetaData const &meta) const -> void;

  /// Keep the pack a template's written use names ("_TypePack").
  auto _FindTypePack(TypeSymbol const &sym) -> void;

  /// Package access and visibility of what this written name names.
  auto _CheckAccess(TypeSymbol &type_sym, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// Name the written generic arguments after "params", in place;
  /// an exempt type's ("names_only") under "AllowBorrowedTypeArgs".
  auto _NameArgs(
    TypeSymbol &type_sym, GenericParameterGroupAst const &params,
    bool names_only, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// Solve the arguments not written (the evidence, constraints and
  /// defaults) and write the solution into this name; the identity
  /// of the instance the solution names (made or not), if it names
  /// one. A pack solved to no elements writes nothing, so the name
  /// alone cannot say it is the instance ("V[Ts=()]" is written "V").
  auto _SolveArgs(TypeSymbol &type_sym, ScopeManager &sm,
    CompilerMetaData &meta) -> analyse::scopes::TypeId;


  /// Find or make the instantiation this name's solution names
  /// ("solved"), else the one its written arguments key, and stamp
  /// it: a name is an instance when its solution is one, whatever it
  /// writes. False when it cannot be made yet ("comp_generics::IsPending").
  auto _FindOrMakeInstance(
    TypeSymbol &type_sym, analyse::scopes::TypeId solved, ScopeManager &sm,
    CompilerMetaData &meta) -> bool;

  /// The unbound type pack this name, written as a type on its own, resolved to: E124 wherever it is analysed again
  /// ("Stage7_AnalyseSemantics"). Not cloned, as an instance binds the pack.
  TypeSymbol const *_TypePack = nullptr;

  /// The identity of the template (or alias) this name's head resolved to where it was analysed with arguments ("Alloc"
  /// of "Alloc[T]"). Kept through "Clone", "SubstituteSelf" and "WithGns", and handed to "WithoutGns", so the stripped
  /// name resolves to that declaration from anywhere ("Scope::FindBoundTypeSymbolById") rather than by its spelling.
  mutable analyse::scopes::TypeId _StampedTemplateId = nullptr;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::TypeIdentifierAst)
