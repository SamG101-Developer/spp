module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.type_identifier_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.held_back;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.packs;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_statement_ast;
import spp.asts.type_unary_expression_ast;
import spp.asts.type_unary_expression_operator_ast;
import spp.asts.type_unary_expression_operator_borrow_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lsp.resolution_index;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Whether a borrow may be written somewhere in "type": a convention
  /// on it or inside its generic arguments. A type spelled any other
  /// way (a variant, a namespaced name) answers yes, so it is looked at
  /// properly; this only spares the common case its sup lookup.
  static auto MayHoldWrittenBorrow(TypeAst const &type) -> bool;

  /// The instances, by identity, whose arguments have passed their checks against their parameters: the type
  /// arguments' constraints, from the pre-analysis stage unless a substituted type is read
  /// ("SkipSubstitutedConstraintChecks"), and the comp arguments' types, once the sups are attached
  /// ("GenericSolver::Solve"). A check is the instance's, so a name whose instance another name checked is not checked
  /// again ("TypeIdentifierAst::_RecheckArgs"). Only a check that passed is recorded. Per compile
  /// ("TypeIdentifierAst::ClearCompileState"). Here, not in the class: a static "Set" member ICEs GCC.
  static auto TypeArgsChecked = Set<analyse::scopes::TypeId>();
  static auto CompArgsChecked = Set<analyse::scopes::TypeId>();
}

auto spp::asts::MayHoldWrittenBorrow(TypeAst const &type) -> bool {
  if (type.GetConvention() != nullptr) { return true; }
  auto const *const id = type.To<TypeIdentifierAst>();
  if (id == nullptr) { return true; }
  return genex::any_of(id->GnArgGroup->GetTypeArgs(), [](auto const *arg) {
    return MayHoldWrittenBorrow(*arg->TypeVal);
  });
}

SPP_MOD_BEGIN
auto spp::asts::TypeIdentifierAst::FromIdentifier(
  IdentifierAst const &identifier) -> Shared<TypeIdentifierAst> {
  return MakeShared<TypeIdentifierAst>(identifier.PosStart(), Str(identifier.Val), nullptr);
}

auto spp::asts::TypeIdentifierAst::FromString(
  Str const &identifier) -> Shared<TypeIdentifierAst> {
  return MakeShared<TypeIdentifierAst>(0uz, Str(identifier), nullptr);
}

spp::asts::TypeIdentifierAst::TypeIdentifierAst(
  const std::size_t pos,
  Str &&name,
  decltype(GnArgGroup) generic_arg_group) :
  TypeIdentifierAst(pos, std::move(name), spp::utils::Intern(name), std::move(generic_arg_group)) {
}

spp::asts::TypeIdentifierAst::TypeIdentifierAst(
  const std::size_t pos,
  Str &&name,
  const spp::utils::InternedId name_id,
  decltype(GnArgGroup) generic_arg_group) :
  Name(std::move(name)),
  GnArgGroup(std::move(generic_arg_group)),
  _Pos(pos),
  _NameId(name_id),
  _IsNeverType(false),
  _IsSelfType(false),
  _HasAnalysed(false),
  _IsSourceWritten(false) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnArgGroup);
  if (Name == "Self") { _IsSelfType = true; }
}

spp::asts::TypeIdentifierAst::~TypeIdentifierAst() = default;

auto spp::asts::TypeIdentifierAst::operator<=>(
  const TypeIdentifierAst &that) const -> Ordering {
  return EqualsTypeIdentifier(that);
}

auto spp::asts::TypeIdentifierAst::operator==(
  const TypeIdentifierAst &that) const -> bool {
  return EqualsTypeIdentifier(that) == Ordering::equal;
}

auto spp::asts::TypeIdentifierAst::EqualsTypeIdentifier(
  TypeIdentifierAst const &other) const -> Ordering {
  // Equality is based on the name and generics.
  return Name == other.Name and *GnArgGroup == *other.GnArgGroup
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::TypeIdentifierAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsTypeIdentifier(*this);
}

auto spp::asts::TypeIdentifierAst::PosStart() const -> std::size_t {
  // Use the static pos field, unless this replaces a written type.
  if (_HasSourceSpan()) { return _SpanStart; }
  return _Pos;
}

auto spp::asts::TypeIdentifierAst::PosEnd() const -> std::size_t {
  // Use the "]" of the generic arguments written after the name,
  // else the name. Arguments the compiler filled in have no "]"
  // of their own, or one that is not after this name.
  if (_HasSourceSpan()) { return _SpanEnd; }
  const auto name_end = _Pos + Name.length();
  const auto tok_r = GnArgGroup->TokR.get();
  return tok_r != nullptr and tok_r->PosStart() >= name_end ? tok_r->PosEnd() : name_end;
}

auto spp::asts::TypeIdentifierAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto t = MakeUnique<TypeIdentifierAst>(_Pos, Str(Name), _NameId, AstClone(GnArgGroup));
  _CopyStateTo(*t);
  return t;
}

auto spp::asts::TypeIdentifierAst::CloneShared() const -> Shared<Ast> {
  auto t = MakeShared<TypeIdentifierAst>(_Pos, Str(Name), _NameId, AstClone(GnArgGroup));
  _CopyStateTo(*t);
  return t;
}

auto spp::asts::TypeIdentifierAst::_CopyStateTo(TypeIdentifierAst &t) const -> void {
  t._IsNeverType = _IsNeverType;
  t._IsSourceWritten = _IsSourceWritten;
  t._IsPackPosition = _IsPackPosition;
  t._StampedTemplateId = _StampedTemplateId;
  CopyTypeStateTo(t);
}

auto spp::asts::TypeIdentifierAst::ToString() const -> Str {
  // Reuse the cached stringification (identical content: Name + GnArgGroup->ToString()) to avoid rebuilding the
  // string (and recursively re-stringifying every generic argument) on each call.
  return Str(ToView());
}

auto spp::asts::TypeIdentifierAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Todo: Add higher order generic checks into the unit tests (self and generic type).
  IMPORT_UTILS;
  auto solved_instance = analyse::scopes::TypeId(nullptr);
  const auto scope = _AnalysisScope(sm, meta);

  // An analysed node is still checked: a signature's types are first analysed before the sups are attached, so the
  // borrow check is made on the way back.

  // A provisional resolution is made again, once, now the sups are attached: as the analysis before it, from the start.
  if (_HasAnalysed and _Provisional and meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics) {
    _HasAnalysed = false;
    _Provisional = false;
  }

  if (_HasAnalysed) {
    _RecheckArgs(sm, meta);
    _CheckBorrowedArgs(*scope, Nullopt, meta);
    _CheckTypePack(meta);
    return;
  }

  // What it was recorded as while it could not be made.
  if (_StampedTypeId != nullptr and _StampedTypeId->HasUnevaluated) { _StampedTypeId = nullptr; }

  // An instantiation that keeps nesting is reported, rather
  // than left to overflow the stack. One growing wider instead
  // ("f[(T, T)]" inside "f[T]") is refused where the function
  // is instantiated (E109).
  const auto _depth = monomorphization::InstantiationDepth(*this);
  RaiseIf<SppHigherOrderGenericsNotSupportedError>(
    IsSelfType() and not GnArgGroup->Args.empty(),
    ERR_ARGS(*this, *GnArgGroup));
  if (IsSelfType() and meta.CurrentStage < CompilerStage::kAnalyseSemantics) {
    if (meta.CurrentStage >= CompilerStage::kLoadSupScopes) {
      ignore = member_lookup::FindTypeSymbolOrError(*scope, *this);
    }
    _HasAnalysed = true;
    return;
  }

  // Determine the scope and get the type symbol.
  // Resolved once: a name carrying the identity it resolved to where it was written keeps that meaning - through this
  // scope's binding of it, if there is one - rather than being looked up again by its spelling here, where the same
  // spelling can name something else (a caller's "T" substituted into a callee whose own parameter is "T").
  if (_StampedTypeId != nullptr and GnArgGroup->Args.empty()
    and sm.CurrentScope->FindBoundTypeSymbolById(_StampedTypeId) != nullptr) {
    _HasAnalysed = true;
    _CheckTypePack(meta);
    return;
  }

  // A compiler-built name (read back from an identity, "type_resolution::ReadType") carries its arguments named and
  // stamped, so where its checks are skipped and nothing is provisional, an instance found through its stamp is what
  // the full path would find. Not marked analysed: an analysis that does check resolves it then.
  if (_StampedTypeId != nullptr and not _IsSourceWritten and meta.SkipSubstitutedConstraintChecks
    and meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics
    and sm.CurrentScope->FindBoundTypeSymbolById(_StampedTypeId) != nullptr) {
    return;
  }

  // Using a postfix type expression before stage 5 is
  // currently an error, because nested types are not
  // attached to their owner, via sup scopes, until stage 5.
  RaiseIf<SppFeatureNotYetSupportedError>(
    meta.TypeAnalysisTypeScope != nullptr and scope->LinkedTypeSymbol != nullptr
    and meta.CurrentStage < CompilerStage::kAttachSupScopes and scope->FindHeadSymbol(*this) == nullptr,
    ERR_ARGS(NotYetSupportedFeature::NestedTypeBeforeSupScopes, *scope->LinkedTypeSymbol->Name, *this));

  const auto type_sym = member_lookup::FindTypeSymbolOrError(
    *scope, *WithoutGns()->As<TypeIdentifierAst>());
  _ResolvedSym = type_sym;
  _RecheckedAt = meta.CurrentStage;
  _FindTypePack(*type_sym);
  _CheckTypePack(meta);

  // Use the hook to record information for the resolution and
  // completion plugin.
  if (_IsSourceWritten) {
    lsp::resolution_index::RecordType(
      *this, sm, meta, FromPtr(type_sym));
  }

  if (IsSelfType()) {
    _HasAnalysed = true;
    return;
  }

  // The head of a name is its template (or alias) wherever the
  // name is read again - with written arguments, or with none
  // yet and defaults filled in below ("Ord" becomes "Ord[Rhs=Self]").
  // Through a "use" of a class, the class: an instance made
  // from this name carries it in its own, and a block found
  // through that name is registered against the class, not the
  // "use".
  if (not type_sym->IsGn()) { _StampedTemplateId = NameTypeIdOf(*type_sym->InstanceTemplate()); }

  // Which modules can name the package it is in, and its visibility ("_CheckAccess").
  _CheckAccess(*type_sym, sm, meta);

  static const auto no_gn_params = GenericParameterGroupAst::NewEmpty();
  auto const *const gn_param_group = type_sym->GnParams() != nullptr ? type_sym->GnParams() : no_gn_params.get();

  if (not type_sym->IsGn()) {
    // An exempt type ("_CheckBorrowedArgs") makes its arguments, and
    // everything inside them, exempt: while they are named (which
    // analyses them) and analysed. Only asked when a borrow may be
    // written in them, as reading the sups is not free.
    const auto names_only = _NamesOnly(*type_sym, sm, meta);
    _NameArgs(*type_sym, *gn_param_group, names_only, sm, meta);

    // Analyse the generic arguments. Naming an abstract type as
    // one ("B[A]") produces no value of it; an instantiation that
    // holds one in an attribute is checked there, where the value
    // would be.
    // Skipping the generic checks leaves a template with parameters not a type yet ("Vec" named bare, its arguments
    // filled where it is used), so it is not marked analysed; one with none has nothing to skip, and is finished.
    if (meta.SkipTypeAnalysisGnChecks and not gn_param_group->Params.empty()) { return; }
    meta.TypeAnalysisTypeScope = nullptr;
    _AnalyseArgs(*GnArgGroup, names_only, sm, meta);
    if (not names_only) { _CheckBorrowedArgs(*sm.CurrentScope, FromPtr(type_sym), meta); }

    // Solve the arguments not written: from the evidence a use site
    // handed this name, the constraints and the defaults.
    if (not gn_param_group->Params.empty()) { solved_instance = _SolveArgs(*type_sym, sm, meta); }
  }
  else {
    RaiseIf<SppHigherOrderGenericsNotSupportedError>(
      not GnArgGroup->Args.empty(),
      ERR_ARGS(*this, *GnArgGroup));
  }

  // Its instantiation, found or made by identity ("_FindOrMakeInstance").
  // One whose value cannot be worked out yet is not made: this name is
  // analysed again, from the start, once it can.
  if (not _FindOrMakeInstance(*type_sym, solved_instance, sm, meta)) { return; }

  // The stringification is dropped rather than kept, because this pass is what settles the value it was built from;
  // the next reader rebuilds it once and every reader after that shares it, for as long as the value stands.
  // Resolved once, here, where it is written: the identity a plain name resolved to is recorded, and every later read
  // (a copy substituted into another scope included) reads that identity through its own bindings
  // ("Scope::FindBoundTypeSymbolById") rather than the spelling.
  // A generic template named bare is not a type yet: its arguments are filled in place (inferred from an object
  // initializer's attributes, or its defaults), after which the name means an instantiation, so it records nothing.
  if (GnArgGroup->Args.empty() and _StampedTypeId == nullptr) { type_resolution::StampTypeParts(*this, *scope); }

  // Its instance is known now: the checks the solve made are its.
  _MarkChecked(meta);
  _HasAnalysed = true;
  _Provisional = _ResolvedProvisionally(meta);
  _CachedStringification.clear();
}

auto spp::asts::TypeIdentifierAst::_CheckBorrowedArgs(
  Scope const &scope, Opt<TypeSymbol&> tmpl, CompilerMetaData const &meta) const -> void {
  IMPORT_UTILS;
  // A borrow is never stored in a value, so it cannot be a generic argument: "Vec[&Str]" would store one. A generator's
  // arguments (its yield) and a function type's (its signature) name a borrow without storing it, so they, and
  // everything inside them (the "(&T, &T)" in "FunRef[(&T, &T), Bool]"), are exempt ("AllowBorrowedTypeArgs"). Read off
  // the sups, so judged once they are attached. Only a borrow written in source is judged: the types the compiler builds
  // (a variant's "Var[&A, B]", a variadic's tuple, a closure's type) and the ones an instantiation
  // substitutes name a borrow judged where it was written (an explicit function argument is judged at its call). A
  // type with a field of the argument ("Opt[&Str]") is made, and its field judged, before stage 6: that is reported at
  // the written borrow too ("ClassAttributeAst", "InstantiatedFrom").
  if (not _IsSourceWritten or meta.AllowBorrowedTypeArgs) { return; }
  if (meta.CurrentStage < CompilerStage::kPreAnalyseSemantics) { return; }
  for (auto const *const arg : GnArgGroup->GetTypeArgs()) {
    // A variant holding a borrow ("&Str or None") stores it as well.
    if (not type_predicates::IsTypeBorrowed(*arg->TypeVal, scope)) { continue; }
    if (not tmpl.has_value()) { tmpl = FromPtr(member_lookup::FindTypeSymbolOrError(scope, *WithoutGns()->As<TypeIdentifierAst>())); }
    if (marker_sups::HoldsNoValueOfItsArgs(*tmpl, scope)) { return; }
    Raise<SppSecondClassBorrowViolationError>(ERR_ARGS(*arg->TypeVal, *arg->TypeVal, "generic argument"));
  }
}

auto spp::asts::TypeIdentifierAst::_CheckTypePack(
  CompilerMetaData const &meta) const -> void {
  IMPORT_UTILS;
  // A type pack ("..Ts") is a list of types, not a type (D2): only a generic argument ("Tup[Ts]") or a variadic
  // parameter's element type ("..xs: Ts") may name it, as the parser marks ("MarkPackPosition"). An instance binds it,
  // so only a template's written use is judged. The name is resolved once, with the symbol the main path finds, as a
  // lookup per analysis of every written type is not free: the pack it names is kept ("_TypePack", not cloned, as an
  // instance binds it), for the analyses after, which return early. The first is often before the check applies (a
  // signature's types are resolved while sups are attached).
  if (_TypePack == nullptr or meta.CurrentStage < CompilerStage::kPreAnalyseSemantics) { return; }
  Raise<SppPackNotTypeError>(ERR_ARGS(*this, *_TypePack->Name));
}

auto spp::asts::TypeIdentifierAst::_FindTypePack(
  TypeSymbol const &sym) -> void {
  // The pack a template's written use names, kept for the analyses after ("_CheckTypePack").
  if (not _IsSourceWritten or _IsPackPosition or not GnArgGroup->Args.empty()) { return; }
  if (sym.IsGn() and sym.IsVariadic and sym.AsBound() == &sym) { _TypePack = &sym; }
}

auto spp::asts::TypeIdentifierAst::_CheckAccess(
  TypeSymbol &type_sym, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Which modules can name a package is known from the start, unlike visibility. Visibility is on a class's symbol
  // from stage 5, so a name read before then (a signature's or an attribute's type) is checked once every module has
  // finished it. A generic parameter has none of its own: it is its argument. A symbol a "use" brought in is private
  // to its module whatever its annotations, so it is checked at once: a later error must not hide that it was named
  // from another module.
  if (not _IsSourceWritten or type_sym.ScopeDefinedIn == nullptr or type_sym.Name->Name != Name) { return; }
  visibility_utils::CheckPackageAccess(type_sym, *type_sym.ScopeDefinedIn, *this, sm, meta);
  if (meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics or type_sym.IsImport()) {
    _CheckVisibility(type_sym, sm, meta);
  }
  else if (not meta.IgnoreAccessModifierViolations and not type_sym.IsGn()) {
    _PendingVisibility.push_back({.Written = AstClone(this), .Sym = &type_sym, .From = sm.CurrentScope});
  }
}

auto spp::asts::TypeIdentifierAst::_NameArgs(
  TypeSymbol &type_sym, GenericParameterGroupAst const &params, const bool names_only,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  if (not names_only) {
    generic_inference::NameGnArgsIn(*GnArgGroup, params, FromPtr(type_sym.LinkedScope), *this, sm, meta);
    return;
  }
  const auto _meta_guard = MetaGuard(meta);
  meta.AllowBorrowedTypeArgs = true;
  generic_inference::NameGnArgsIn(*GnArgGroup, params, FromPtr(type_sym.LinkedScope), *this, sm, meta);
}

auto spp::asts::TypeIdentifierAst::_ChecksDue(
  CompilerMetaData const &meta) -> Pair<bool, bool> {
  return {
    meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics and not meta.SkipSubstitutedConstraintChecks,
    meta.CurrentStage >= CompilerStage::kAttachSupScopes};
}

auto spp::asts::TypeIdentifierAst::_SolveArgs(
  TypeSymbol &type_sym, ScopeManager &sm, CompilerMetaData &meta) -> analyse::scopes::TypeId {
  IMPORT_UTILS;
  auto solved_instance = analyse::scopes::TypeId(nullptr);
  auto solver = generic_inference::GenericSolver(type_sym, sm, meta);
  solver.Give(std::move(GnArgGroup->Args));
  if (auto evidence = std::exchange(_Evidence, nullptr); evidence != nullptr) {
    generic_inference::GiveEvidence(solver, std::move(*evidence), type_sym, *this, sm);
  }
  solver.Solve(*this);

  // The arguments are written into this name to be shown and
  // read again, recording what they mean, so they are not
  // analysed again; an instance made already is found by the
  // solution's identity, so they are not keyed again either. A
  // variant's identity is its members' set ("InstanceIdOfArgs").
  if (const auto solved = solver.SolvedArgsId(); solved != nullptr) {
    solved_instance = InstanceIdOfArgs(*type_sym.InstanceTemplate(), solved);
  }
  GnArgGroup->Args = solver.TakeArgs();
  return solved_instance;
}

auto spp::asts::TypeIdentifierAst::_FindOrMakeInstance(
  TypeSymbol &type_sym, const analyse::scopes::TypeId solved, ScopeManager &sm, CompilerMetaData &meta) -> bool {
  IMPORT_UTILS;
  // An instantiation is identified by its template and what
  // its arguments resolve to where they are written - not by
  // its spelling, which is all the symbol table keys on:
  // "Box[T]" inside "sup [T] Box[T]" and inside "cls Box[T]"
  // name different "T"s, so they are different types, and
  // "Vec[S32]" is one type however it is written. The
  // arguments are read from the current scope: "scope" is
  // the namespace a qualified name ("main::Box[T=T]") is
  // resolved in.
  // An instance either way: the solution's (a pack solved to no elements writes no argument), else the written
  // arguments'. Found, and made, under the identity's own template: through a "use" of a class, that is the class.
  const auto solved_is_instance = solved != nullptr and analyse::scopes::HeaderOf(solved).Kind == analyse::scopes::TypeKey::Tag::Inst;
  if (solved_is_instance or not GnArgGroup->Args.empty()) {
    const auto id = solved_is_instance ? solved : sm.CurrentScope->InstanceIdOf(type_sym, GnArgGroup->Args);
    if (held_back::IsPending(id)) {
      // Recorded by what it is: an alias is its target.
      const auto target = type_sym.InstanceTemplate()->AliasTargetId(analyse::scopes::HeaderOf(id).Args);
      _StampedTypeId = target != nullptr ? target : id;
      return false;
    }
    auto const *const instance = monomorphization::FindOrMakeClsInstance(
      *this, type_sym.InstanceTemplate()->SharedFromThis<TypeSymbol>(), id, sm, meta);

    // Stamped with it, so a lookup of this name from anywhere finds this instantiation, re-read through the bindings of
    // the scope asking ("Scope::FindBoundTypeSymbolById") rather than by spelling.
    if (_StampedTypeId == nullptr) { _StampedTypeId = NameTypeIdOf(*instance); }
  }
  return true;
}

auto spp::asts::TypeIdentifierAst::_ResolvedProvisionally(
  CompilerMetaData const &meta) const -> bool {
  IMPORT_UTILS;
  // A call is evaluated from stage 7 on ("comp_generics::IsEvaluatingKeys").
  if (meta.CurrentStage >= CompilerStage::kAnalyseSemantics) { return false; }
  return genex::any_of(GnArgGroup->Args, [](auto const &arg) {
    if (arg->IsCompArg()) { return comp_generics::NeedsSupScopesToType(*arg->CompVal.Get()); }
    auto const *const part = arg->TypeVal != nullptr ? arg->TypeVal->LastTypePart() : nullptr;
    return part != nullptr and part->_Provisional;
  });
}

auto spp::asts::TypeIdentifierAst::_NamesOnly(
  TypeSymbol &type_sym, ScopeManager &sm, CompilerMetaData &meta) const -> bool {
  IMPORT_UTILS;
  return meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics
    and genex::any_of(GnArgGroup->GetTypeArgs(), [](auto const *arg) { return MayHoldWrittenBorrow(*arg->TypeVal); })
    and marker_sups::HoldsNoValueOfItsArgs(type_sym, *sm.CurrentScope);
}

auto spp::asts::TypeIdentifierAst::_AnalyseArgs(
  GenericArgumentGroupAst &args, const bool names_only, ScopeManager &sm, CompilerMetaData &meta) -> void {
  const auto _meta_guard = MetaGuard(meta);
  meta.TypeAnalysisTypeScope = nullptr;
  if (names_only) { meta.AllowBorrowedTypeArgs = true; }
  args.Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::TypeIdentifierAst::_RecheckArgs(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Once per stage: a check only becomes due when the stage moves on.
  if (_ResolvedSym == nullptr or _ResolvedSym->IsGn() or meta.CurrentStage <= _RecheckedAt) { return; }
  if (meta.SkipTypeAnalysisGnChecks) { return; }
  _RecheckedAt = meta.CurrentStage;

  // The nested arguments first, as the analysis that resolved this name analysed them.
  const auto names_only = _NamesOnly(*_ResolvedSym, sm, meta);
  _AnalyseArgs(*GnArgGroup, names_only, sm, meta);

  // Then the argument checks not yet made, by solving again over the arguments the first analysis resolved: a copy named
  // as the first solve was given them (naming stamps each comp argument with its parameter), not analysed again, as the
  // line above rechecked them and the copy keeps their stamps. Given every argument, the solver infers nothing, and only
  // checks ("GenericSolver::Solve").
  const auto [types_due, comps_due] = _ChecksDue(meta);
  const auto checked = [this](auto const &instances) {
    return _StampedTypeId != nullptr and instances.contains(_StampedTypeId);
  };
  if ((not types_due or checked(TypeArgsChecked)) and (not comps_due or checked(CompArgsChecked))) { return; }
  auto const *const gn_params = _ResolvedSym->GnParams();
  if (gn_params != nullptr and not gn_params->Params.empty() and not GnArgGroup->Args.empty()) {
    auto solver = generic_inference::GenericSolver(*_ResolvedSym, sm, meta);
    const auto named_copy = [&] {
      return generic_inference::NamedGnArgs(*GnArgGroup, *gn_params, FromPtr(_ResolvedSym->LinkedScope), *this, sm, meta);
    };
    auto named = [&] {
      if (not names_only) { return named_copy(); }
      const auto _meta_guard = MetaGuard(meta);
      meta.AllowBorrowedTypeArgs = true;
      return named_copy();
    }();
    solver.Give(std::move(named->Args));
    solver.Solve(*this);
  }
  _MarkChecked(meta);
}

auto spp::asts::TypeIdentifierAst::IsNeverType() const noexcept -> bool {
  return _IsNeverType;
}

auto spp::asts::TypeIdentifierAst::MarkNeverType() -> void {
  _IsNeverType = true;
}

auto spp::asts::TypeIdentifierAst::IsSelfType() const noexcept -> bool {
  return _IsSelfType;
}

auto spp::asts::TypeIdentifierAst::ClearSourceWritten() -> void {
  _IsSourceWritten = false;
  for (auto const &arg : GnArgGroup->Args) {
    if (arg->IsTypeArg()) { arg->TypeVal->ClearPartsSourceWritten(); }
  }
}

auto spp::asts::TypeIdentifierAst::MarkSourceWritten() -> void {
  _IsSourceWritten = true;
}

auto spp::asts::TypeIdentifierAst::MarkPackPosition() -> void {
  _IsPackPosition = true;
}

auto spp::asts::TypeIdentifierAst::LastTypePart() const -> TypeIdentifierAst const* {
  return this;
}

auto spp::asts::TypeIdentifierAst::LastTypePart() -> TypeIdentifierAst* {
  return this;
}

auto spp::asts::TypeIdentifierAst::WithoutGns() const -> Shared<TypeAst> {
  // Use cache if available.
  if (not _CachedWithoutGns) {
    const auto stripped = MakeShared<TypeIdentifierAst>(_Pos, Str(Name), _NameId, nullptr);
    stripped->_IsNeverType = _IsNeverType;
    _CachedWithoutGns = stripped;
  }

  // A plain name without its (absent) generics is still itself, so it resolves as its written identity says; a generic
  // name's stripped form names the template, so it resolves as its template's does. Set on every call: the identity can
  // arrive after the copy is cached, and arguments can be added to a node in place ("ClassPrototypeAst" fills its own
  // name's). The copy is this node's own - "Clone" no longer shares it, as a shared copy took whichever node asked last's.
  _CachedWithoutGns->StampTypeId(
    GnArgGroup->Args.empty() ? _StampedTypeId : _StampedTemplateId);
  return _CachedWithoutGns;
}

auto spp::asts::TypeIdentifierAst::IsCompilerGeneratedType() const -> bool {
  // Types starting with "$" are compiler generated: the
  // lexer has no "$" token, so no written name has one.
  return Name[0] == '$';
}

auto spp::asts::TypeIdentifierAst::IsTypeIdentifier() const noexcept -> bool {
  return true;
}

auto spp::asts::TypeIdentifierAst::AnkerlHash() const -> std::size_t {
  // Hash based on the name only.
  return Hash<Str>()(Name);
}

auto spp::asts::TypeIdentifierAst::ToView() const -> StrView {
  if (GnArgGroup->Args.empty()) {
    return Name;
  }

  // Cached once analysed: its arguments are named and settled then (the early returns that also mark it analysed are
  // for names with none).
  if (_CachedStringification.empty() or not _HasAnalysed) {
    _CachedStringification = Name;
    _CachedStringification.append(GnArgGroup->ToString());
  }
  return _CachedStringification;
}

auto spp::asts::TypeIdentifierAst::NsPartsInto(
  Vec<IdentifierAst const*> &) const -> void {
}

auto spp::asts::TypeIdentifierAst::TypePartsInto(
  Vec<TypeIdentifierAst const*> &out) const -> void {
  out.emplace_back(this);
}

auto spp::asts::TypeIdentifierAst::InferFrom(
  analyse::utils::generic_inference::Evidence &&evidence) -> void {
  _Evidence = MakeUnique<analyse::utils::generic_inference::Evidence>(std::move(evidence));
}

auto spp::asts::TypeIdentifierAst::_CheckVisibility(
  TypeSymbol const &type_sym, ScopeManager &sm, CompilerMetaData &meta) const
  -> void {
  IMPORT_UTILS;

  // A type declared in a "sup" block is a member of the type
  // that block is over, so it follows the type-level rule
  // like the block's attributes and methods do. Anything else
  // is a module member.
  auto const *const owner_sym = analyse::utils::sup_blocks::OwnerSymOf(*type_sym.ScopeDefinedIn);

  if (owner_sym != nullptr and owner_sym->LinkedScope != nullptr) {
    visibility_utils::CheckTypeTypeVisibility(type_sym, *this, *owner_sym->LinkedScope->NonGnScope, sm, meta);
  }
  else {
    visibility_utils::CheckModuleTypeVisibility(type_sym, *this, *type_sym.ScopeDefinedIn, sm, meta);
  }
}

auto spp::asts::TypeIdentifierAst::CheckPendingVisibility(
  ScopeManager &sm)
  -> void {
  auto pending = std::move(_PendingVisibility);
  _PendingVisibility.clear();
  for (auto const &[written, sym, from] : pending) {
    auto tm = sm.NewManagerAt(FromPtr(from));
    auto meta = CompilerMetaData();
    meta.CurrentStage = CompilerStage::kPreAnalyseSemantics;
    written->_CheckVisibility(*sym, tm, meta);
  }
}

auto spp::asts::TypeIdentifierAst::ClearCompileState() -> void {
  _PendingVisibility.clear();
  TypeArgsChecked.clear();
  CompArgsChecked.clear();
}

auto spp::asts::TypeIdentifierAst::_MarkChecked(
  CompilerMetaData const &meta) const -> void {
  if (_StampedTypeId == nullptr) { return; }
  const auto [types_due, comps_due] = _ChecksDue(meta);
  if (types_due) { TypeArgsChecked.insert(_StampedTypeId); }
  if (comps_due) { CompArgsChecked.insert(_StampedTypeId); }
}

SPP_MOD_END
