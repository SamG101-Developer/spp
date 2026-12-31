module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.scope;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.instances;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbol_table;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.compiler.module_tree;
import spp.lex.tokens;
import spp.utils.error_formatter;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.numbers;
import spp.utils.ptr;
import spp.utils.stats;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::compiler, Module);
use_alias(spp::utils::errors, ErrorFormatter);

namespace spp::analyse::scopes {
  using spp::Pair;
  using spp::Vec;
  using spp::analyse::scopes::Scope;
  using spp::analyse::scopes::TypeId;
  using spp::analyse::scopes::TypeSymbol;
  using spp::asts::IdentifierAst;
  using spp::asts::TypeAst;
  using spp::asts::TypeIdentifierAst;

  /// The 2 memoisation generations, starting at "1" because
  /// "0" means "never computed" rather than "computed before
  /// anything moved".
  static std::uint64_t _ScopeLinkageGeneration = 1;

  static std::uint64_t _TypeStructureGeneration = 1;

  /// "SupEditCount": every "Scope::EditSups" stamps the scope it edits with the next value.
  static std::uint64_t _SupEditCount = 0;

  /// The parent module scope: the first ancestor of "scope" (itself included) with an "IdentifierAst"-wrapped scope
  /// name. One walk for both constnesses ("Scope::GetParentModule").
  template <typename S>
  static auto ParentModuleOf(S &start) -> S*;

  /// The top level parent module scope: the ancestor of "scope" (itself included) whose parent is the global scope,
  /// the one with no parent ("Scope::GetTopLevelParentModule").
  template <typename S>
  static auto TopLevelParentModuleOf(S &start) -> S*;

  /// The symbol (a variable or a type) a scope's super scopes file under "name": each direct super scope asked
  /// exclusively, which searches its own in turn, so the search stays in the sup graph rather than escaping into the
  /// enclosing lexical scopes.
  template <typename Symbol, typename Name>
  static auto FindInSupScopesByName(Scope const &scope, Name const &name) -> Symbol*;

  /// The symbol "type"'s stamp is bound to in "scope" ("FindBoundTypeSymbolById"); null when it has no stamp or the
  /// stamp names nothing bound there.
  static auto FindByStamp(Scope const &scope, TypeAst const &type) -> TypeSymbol*;

  /// Whether a node sits in the prelude appended behind its file, rather than in what the author wrote.
  static auto IsFromPrelude(Ast const &ast) -> bool;

  /// Every symbol in one of "scope"'s tables ("table"), then its ancestors' unless "exclusive", and with
  /// "sup_scope_search" each super scope's own (exclusively, as "FindInSupScopesByName" does): what the
  /// "Scope::GetAll*Symbols" collect.
  template <typename Symbol, typename Table>
  static auto AllSymbols(
    Scope const &scope, Table SymbolTable::*table, const bool exclusive, const bool sup_scope_search)
    -> Vec<Symbol*>;

  /// Raise "sym" as a duplicate of "existing" ("what" names the kind) unless "allowed" (a function's mock, met
  /// once per block declaring it; a declaration shadowing an import). The prelude is appended behind the author's
  /// code, so a name it imports is reported through the author's side alone.
  template <typename Symbol>
  static auto RaiseIfDuplicate(
    Symbol const &existing, Symbol const &sym, const bool allowed, const StrView what)
    -> void;

  /// The symbol "scope"'s super scopes file for a parameter identity, searched as a name is
  /// ("FindInSupScopesByName"): each direct super scope, then its own.
  template <typename Symbol, typename ByParam>
  static auto FindInSupScopesByParam(Scope const &scope, const std::uint64_t id, ByParam const &by_param) -> Symbol*;

  /// The binding a scope gives a generic parameter, by the parameter's identity
  /// ("IndividualSymbolTable::FindByParam"): the nearest scope filing one, where a scope asks its own table, then
  /// (inside a "sup" block, whose class's parameters are bound by the block's "Self" instantiation) that
  /// instantiation's; then the super scopes. A scope that files only the parameter itself (or a copy of it) leaves it
  /// unbound there, and the search goes on for a binding further out. Nothing binding it leaves the parameter itself.
  template <typename Symbol, typename ByParam>
  static auto BindingOf(
    Scope const &from, Symbol &param, const std::uint64_t id,
    ByParam const &find_by_param) -> Symbol*;

  /// Given a scope and a fully qualified type, move through the namespace parts of the type into the next namespace
  /// scopes. Returns the innermost scope and the unqualified type (for that scope). Only reached
  /// ("Scope::FindTypeSymbol") for a type that is not a plain identifier. Also whether there was a part to shift
  /// through (a borrow's "&T" has none): the type is then only looked for in that scope.
  static auto ShiftForNamespacedType(
    Scope const &scope, TypeAst const &fq_type)
    -> Tup<Scope const*, TypeIdentifierAst const*, bool>;

  /// The template a name with arguments instantiates, found
  /// from "scope" ("exclusive" as "Scope::FindTypeSymbol"), and
  /// the identity its arguments give that instance there ("Scope::InstanceIdOf"). The identity is
  /// only made when the template has instances to match.
  static auto NamedInstance(
    Scope const &scope, TypeIdentifierAst const &name, bool exclusive) -> Pair<TypeSymbol*, TypeId>;
}

/// [CHECKED]
template <typename S>
auto spp::analyse::scopes::ParentModuleOf(S &start) -> S* {
  for (auto *scope = &start; scope != nullptr; scope = scope->Parent) {
    if (holds_alternative<ScopeIdentifierName>(scope->Name)) { return scope; }
  }
  return nullptr;
}

/// [CHECKED]
template <typename S>
auto spp::analyse::scopes::TopLevelParentModuleOf(S &start) -> S* {
  for (auto *scope = &start; scope != nullptr; scope = scope->Parent) {
    if (scope->Parent != nullptr and scope->Parent->Parent == nullptr) { return scope; }
  }
  return nullptr;
}

template <typename Symbol, typename Name>
auto spp::analyse::scopes::FindInSupScopesByName(Scope const &scope, Name const &name) -> Symbol* {
  for (const auto sup_scope : scope.GetDirectSupScopes()) {
    auto *const sym = [&] {
      if constexpr (std::same_as<Symbol, VariableSymbol>) { return sup_scope->FindVarSymbol(name, true); }
      else { return sup_scope->FindTypeSymbol(name, true); }
    }();
    if (sym != nullptr) { return sym; }
  }
  return nullptr;
}

auto spp::analyse::scopes::FindByStamp(Scope const &scope, TypeAst const &type) -> TypeSymbol* {
  const auto id = type.StampedTypeId();
  return id != nullptr ? scope.FindBoundTypeSymbolById(id) : nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::IsFromPrelude(
  Ast const &ast) -> bool {
  // The prelude is appended behind the author's code, so a
  // position past what they wrote is one of its nodes. Read in
  // the ast's own file.
  const auto formatter = ErrorFormatter::Owning(ast);
  return formatter != nullptr and formatter->IsPastUserSource(ast.PosStart());
}

template <typename Symbol, typename Table>
auto spp::analyse::scopes::AllSymbols(
  Scope const &scope, Table SymbolTable::*table, const bool exclusive, const bool sup_scope_search)
  -> Vec<Symbol*> {
  auto syms = (scope.InternalTable.*table).GetAll();
  if (not exclusive and scope.Parent != nullptr) {
    syms.append_range(AllSymbols<Symbol>(*scope.Parent, table, exclusive, sup_scope_search));
  }
  if (sup_scope_search) {
    for (auto const *sup_scope : scope.GetSupScopes()) {
      syms.append_range(AllSymbols<Symbol>(*sup_scope, table, true, false));
    }
  }
  return syms;
}

template <typename Symbol>
auto spp::analyse::scopes::RaiseIfDuplicate(
  Symbol const &existing, Symbol const &sym, const bool allowed, const StrView what)
  -> void {
  const auto existing_from_prelude = IsFromPrelude(*existing.Name);
  if (existing_from_prelude != IsFromPrelude(*sym.Name)) {
    auto const &mine = existing_from_prelude ? sym : existing;
    RaiseIf<errors::SppIdentifierDuplicateError>(not allowed, ERR_ARGS(*mine.Name, what, mine.IsImport()));
  }
  RaiseIf<errors::SppIdentifierDuplicateError>(not allowed, ERR_ARGS(*existing.Name, *sym.Name, what));
}

template <typename Symbol, typename ByParam>
auto spp::analyse::scopes::FindInSupScopesByParam(Scope const &scope, const std::uint64_t id, ByParam const &by_param) -> Symbol* {
  for (const auto sup_scope : scope.GetSupScopes()) {
    if (auto *const found = by_param(*sup_scope, id); found != nullptr) { return found; }
  }
  return nullptr;
}

template <typename Symbol, typename ByParam>
auto spp::analyse::scopes::BindingOf(
  Scope const &from, Symbol &param, const std::uint64_t id,
  ByParam const &find_by_param) -> Symbol* {
  // The binding function returns a symbol if that symbol's
  // binding parameter's id is the fixed id.
  const auto binding = [id](Symbol *found) -> Symbol* {
    return found != nullptr and found->BindsParamId == id ? found : nullptr;
  };

  // Move upwards through the ancestors, starting from the
  // "from" scope. For each symbol in the scope (discovered
  // by id), if it is bound to the inputted id, then return
  // it.
  for (auto scope = &from; scope != nullptr; scope = scope->Parent) {
    if (const auto found = binding(find_by_param(*scope, id)); found != nullptr) { return found; }

    // Do a search in the class of the "Self" scope.
    if (const auto self_sym = scope->InternalTable.TypeTable.FindSelf();
      self_sym != nullptr
      and self_sym->IsSelf()
      and self_sym->LinkedScope != nullptr
      and self_sym->LinkedScope != scope) {
      if (const auto found = binding(find_by_param(*self_sym->LinkedScope, id)); found != nullptr) { return found; }
    }
  }

  // Finally, search in the sup-scopes because of inheritance
  // discovery.
  if (const auto found = binding(FindInSupScopesByParam<Symbol>(
    from, id, find_by_param)); found != nullptr) {
    return found;
  }

  return &param;
}

auto spp::analyse::scopes::ShiftForNamespacedType(
  Scope const &scope, TypeAst const &fq_type)
  -> Tup<Scope const*, TypeIdentifierAst const*, bool> {
  // Get the namespace and type parts, to get the scopes. Use
  // the appending form, so a type of any depth only uses one
  // allocation per list rather than one per level of the chain.
  auto ns_parts = Vec<IdentifierAst const*>();
  auto type_parts = Vec<TypeIdentifierAst const*>();
  fq_type.NsPartsInto(ns_parts);
  fq_type.TypePartsInto(type_parts);
  // The namespace parts first ("FindNsScope"): a part naming no namespace names no type.
  auto shifted_scope = scope.FindNsScope(ns_parts);
  if (shifted_scope == nullptr) { return {nullptr, type_parts.back(), true}; }

  // Iterate through the type parts (except the final one) next, each only
  // looked for in the namespace or type before it, if there is one.
  const auto in_ns = not ns_parts.empty();
  for (auto i = 0uz; i + 1 < type_parts.size(); ++i) {
    const auto sym = shifted_scope->FindTypeSymbol(FromPtr(type_parts[i]), in_ns or i > 0);
    if (sym == nullptr or sym->LinkedScope == nullptr) { return {nullptr, type_parts.back(), true}; }
    shifted_scope = sym->LinkedScope;
  }

  // Return the type scope, and the final type part.
  return {shifted_scope, type_parts.back(), in_ns or type_parts.size() > 1};
}

auto spp::analyse::scopes::NamedInstance(
  Scope const &scope, TypeIdentifierAst const &name, const bool exclusive) -> Pair<TypeSymbol*, TypeId> {
  // Get the template the name's head names (the name without
  // its arguments); with no instances registered for it,
  // return it with no type id.
  const auto tmpl = scope.FindHeadSymbol(name, exclusive);
  if (tmpl == nullptr or tmpl->Instances == nullptr) { return {tmpl, nullptr}; }

  // Otherwise, return the template and the identity the
  // name's generic args give its instance here.
  return {tmpl, scope.InstanceIdOf(*tmpl, name.GnArgGroup->Args, FromPtr(tmpl->GnParams()))};
}

/// [CHECKED]
auto spp::analyse::scopes::ScopeLinkageGeneration() -> std::uint64_t {
  // Get the current scope linkage generation based on scope
  // movement in trees. Used by the symbols to cache the fully
  // qualified name on a type symbol.
  return _ScopeLinkageGeneration;
}

/// [CHECKED]
auto spp::analyse::scopes::BumpScopeLinkageGeneration() -> void {
  // A scope moving in the tree changes the method set, so
  // bump the scope linkage generation, forcing caches to be
  // cleared; this is the coarser of the two cache bumps.
  ++_ScopeLinkageGeneration;
  ++_TypeStructureGeneration;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeStructureGeneration() -> std::uint64_t {
  // Get the current type structure generation based on sup
  // scope attachment and similar scope-reachability in the
  // [scope manager]'s tree.
  return _TypeStructureGeneration;
}

auto spp::analyse::scopes::SupEditCount() -> std::uint64_t {
  return _SupEditCount;
}

/// [CHECKED]
auto spp::analyse::scopes::BumpTypeStructureGeneration() -> void {
  // A change in the sup-scope or overall scope-reaching
  // capability of the tree requires this generation to be bumped,
  // because new fields are accessible or no longer accessible.
  ++_TypeStructureGeneration;
}

SPP_MOD_BEGIN

spp::analyse::scopes::Scope::Scope(
  ScopeName name, Opt<Scope&> parent, Opt<Ast&> ast,
  Opt<ErrorFormatter&> error_formatter) :
  Name(std::move(name)),
  Parent(ToPtr(parent)),
  AstNode(ToPtr(ast)),
  NonGnScope(this),
  _ErrorFormatter(ToPtr(error_formatter)) {
  spp::utils::stats::Bump(spp::utils::stats::Counter::ScopesCreated);
}

spp::analyse::scopes::Scope::Scope(Scope const &other, const std::size_t depth, const std::size_t own_depth) :
  Name(other.Name),
  Parent(other.Parent),
  AstNode(other.AstNode),
  LinkedTypeSymbol(other.LinkedTypeSymbol),
  LinkedNamespaceSymbol(other.LinkedNamespaceSymbol),
  NonGnScope(other.NonGnScope),
  _ErrorFormatter(nullptr) {
  spp::utils::stats::Bump(spp::utils::stats::Counter::ScopesCopied);
  if (own_depth > 0) { InternalTable.DeepCopyFrom(other.InternalTable); }
  else { InternalTable.ShallowCopyFrom(other.InternalTable); }

  // Copy the children recursively, as far down as asked.
  if (depth == 0) { return; }
  for (auto const &child_scope : other.Children) {
    auto child_copy = MakeUnique<Scope>(*child_scope, depth - 1, own_depth > 0 ? own_depth - 1 : 0);
    child_copy->Parent = this;
    Children.emplace_back(std::move(child_copy));
  }
}

spp::analyse::scopes::Scope::~Scope() = default;

/// [CHECKED]
auto spp::analyse::scopes::Scope::NewGlobal(Module const &mod)
  -> Shared<Scope> {
  // Create a new global scope (no parent or ast for the global
  // scope). This is a master scope for all scope managers.
  auto scope_name = ScopeBlockName::FromParts(
    "__global__", {}, 0);
  auto glob_scope = MakeShared<Scope>(
    std::move(scope_name), Nullopt, Nullopt, FromPtr(mod.Formatter.get()));

  // Inject the "_global" namespace symbol into this scope to make
  // lookups orthogonal.
  auto glob_ns_sym_name = MakeShared<IdentifierAst>(0uz, "_global");
  auto glob_ns_sym = MakeShared<NamespaceSymbol>(
    std::move(glob_ns_sym_name), glob_scope.get());
  glob_scope->LinkedNamespaceSymbol = std::move(glob_ns_sym);

  // Return the global scope.
  return glob_scope;
}

auto spp::analyse::scopes::Scope::Tree() const -> ScopeTree* {
  // Up to the global scope, which knows its tree.
  auto const *scope = this;
  while (scope->Parent != nullptr) { scope = scope->Parent; }
  return scope->OwningTree;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetErrorFormatter() const -> ErrorFormatter* {
  // Return this scope's error formatter, or the parent's if
  // it doesn't exist.
  const auto this_formatter = _ErrorFormatter;
  return this_formatter != nullptr
    ? this_formatter
    : Parent->GetErrorFormatter();
}

auto spp::analyse::scopes::Scope::IsInTemplate() const -> bool {
  for (auto const *s = this; s != nullptr; s = s->Parent) {
    if (genex::any_of(s->GetAllTypeSymbols(true), [](auto const *sym) { return sym->Kind == TypeKind::GnTypeParam; })) {
      return true;
    }
    if (genex::any_of(s->GetAllVarSymbols(true), [](auto const *sym) {
      return sym->Kind == VariableKind::GnCompParam;
    })) { return true; }
  }
  return false;
}

auto spp::analyse::scopes::Scope::BoundGns() const -> Vec<BoundGn> {
  // Each binding beside the depth of the scope declaring the parameter it binds, which orders them whatever order
  // they were registered in. Bindings only: an unbound parameter is no generic of this scope. A namespace is never
  // generic, so the walk stops there, rather than scanning every symbol of the module and the global scope.
  auto found = Vec<Pair<std::size_t, BoundGn>>();
  auto type_names = Vec<spp::utils::InternedId>();
  auto comp_names = Vec<spp::utils::InternedId>();
  const auto declared_depth = [](auto const *param) {
    return param != nullptr and param->ScopeDefinedIn != nullptr ? param->ScopeDefinedIn->GetAncestors().size() : 0uz;
  };
  for (auto const *const scope : GetAncestors()) {
    if (scope->LinkedNamespaceSymbol != nullptr) { break; }
    for (auto const *const t : scope->GetAllTypeSymbols(true)) {
      if (not t->IsBound()) { continue; }
      if (genex::contains(type_names, t->Name->NameId())) { continue; }
      type_names.emplace_back(t->Name->NameId());
      auto const *const param = t->BindsParamId != 0 ? FindGnTypeParamById(t->BindsParamId) : nullptr;
      found.emplace_back(declared_depth(param), BoundGn{t->BindsParamId, t, nullptr, TypeIdOfSymbol(*t)});
    }
    for (auto const *const v : scope->GetAllVarSymbols(true)) {
      if (not v->IsBound()) { continue; }
      if (genex::contains(comp_names, v->Name->NameId())) { continue; }
      comp_names.emplace_back(v->Name->NameId());
      auto const *const param = v->BindsParamId != 0 ? FindGnCompParamById(v->BindsParamId) : nullptr;
      found.emplace_back(declared_depth(param), BoundGn{v->BindsParamId, nullptr, v, CompIdOfSymbol(*v)});
    }
  }

  // Outermost declaration first; ties keep the order found.
  std::stable_sort(found.begin(), found.end(), [](auto const &a, auto const &b) { return a.first < b.first; });
  return found | genex::views::transform([](auto const &f) { return f.second; }) | genex::to<Vec>();
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::AddVarSymbol(
  Shared<VariableSymbol> const &sym)
  -> void {
  // Add a variable symbol to the corresponding symbol table.
  InternalTable.VarTable.Add(sym->Name.get(), sym);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::AddVarSymbolCheckConflict(
  Shared<VariableSymbol> const &sym)
  -> void {
  // Cannot allow for duplicate comp definitions. A variable
  // declared here may shadow an import.
  const auto existing_sym = FindVarSymbol(FromPtr(sym->Name.get()), false);
  if (existing_sym != nullptr) {
    // A function's mock, and a "use" (different target) shadowed
    // by a declaration, are not duplicates.
    const auto is_functional = existing_sym->Kind == VariableKind::FnMock;
    const auto is_shadowed_import = existing_sym->IsImport() and not sym->IsImport();
    RaiseIfDuplicate(
      *existing_sym, *sym, is_functional or is_shadowed_import, "comptime variable identifier");
  }

  // Add a variable symbol to the corresponding symbol table.
  InternalTable.VarTable.Add(sym->Name.get(), sym);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::AddTypeSymbol(
  Shared<TypeSymbol> const &sym)
  -> void {
  // Add a type symbol to the corresponding symbol table.
  InternalTable.TypeTable.Add(sym->Name.get(), sym);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::AddTypeSymbolCheckConflict(
  Shared<TypeSymbol> const &sym)
  -> void {
  // Cannot allow for duplicate type definitions. Unlike a
  // comptime variable, a type declared here may not shadow
  // an import either, the prelude's included.
  const auto existing_sym = FindTypeSymbol(FromPtr(sym->Name.get()), false);
  if (existing_sym != nullptr) {
    // A function's mock class ("$F") is made once per block
    // that declares the function, so another block's is met
    // here; it is the same mock, not a redefinition.
    RaiseIfDuplicate(
      *existing_sym, *sym, existing_sym->IsMock(), "type identifier");
  }

  // Add a type symbol to the corresponding symbol table.
  InternalTable.TypeTable.Add(sym->Name.get(), sym);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::AddNsSymbol(
  Shared<NamespaceSymbol> const &sym) -> void {
  // Add a namespace symbol to the symbol table.
  InternalTable.NsTable.Add(sym->Name.get(), sym);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::RemVarSymbol(
  IdentifierAst const &sym_name) -> Shared<VariableSymbol> {
  // Remove a variable symbol from the symbol table.
  return InternalTable.VarTable.Rem(&sym_name);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::RecordLetBinding(Shared<VariableSymbol> const &sym) -> void {
  // Once: what a condition binds is recorded again by each later stage entering
  // the block it leads into ("DeclareBoundWhenTrue").
  if (not genex::contains(LetBindings, sym)) { LetBindings.emplace_back(sym); }
}

auto spp::analyse::scopes::Scope::DeclareLetBinding(Shared<VariableSymbol> const &sym) -> void {
  // Reached once, though a stage can declare it again.
  AddVarSymbol(sym);
  if (not genex::contains(Reached, sym.get())) { Reached.emplace_back(sym.get()); }
  Declarations.emplace_back(sym.get());
}

auto spp::analyse::scopes::Scope::TemporaryHome() -> Scope* {
  auto *home = this;
  while (home->IsOperandScope and home->Parent != nullptr) { home = home->Parent; }
  return home;
}

auto spp::analyse::scopes::Scope::DeclareBoundWhenTrue(
  Vec<Shared<VariableSymbol>> const &bindings) -> void {
  for (auto const &binding : bindings) {
    RecordLetBinding(binding);
    DeclareLetBinding(binding);
  }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::HideLetBindings() -> void {
  // Earlier shadows have already been replaced, so remove the
  // instance from this symbol table that remains.
  Reached.clear();
  Declarations.clear();
  for (auto const &sym : LetBindings) {
    if (InternalTable.VarTable.Find(sym->Name.get()) == sym.get()) {
      InternalTable.VarTable.Rem(sym->Name.get());
    }
  }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::RevealLetBindings() -> void {
  // Replenish the bindings, from the last binding back, so
  // a name ends up meaning the last binding of it (and only
  // the last binding is put back, earlier ones of the same
  // name are skipped). A name is free when it is empty or held
  // by one of this scope's own bindings: a walk that left
  // between two shadows of it filed the earlier one.
  const auto own = [this](VariableSymbol const *held) {
    return genex::any_of(LetBindings, [held](auto const &b) { return b.get() == held; });
  };
  Reached = LetBindings | genex::views::transform([](auto const &b) { return b.get(); }) | genex::to<Vec>();
  auto placed = Set<spp::utils::InternedId>();
  for (auto const &sym : LetBindings | genex::views::reverse) {
    if (not placed.insert(sym->Name->NameId()).second) { continue; }
    if (const auto held = InternalTable.VarTable.Find(sym->Name.get()); held == nullptr or own(held)) {
      InternalTable.VarTable.Add(sym->Name.get(), sym);
    }
  }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::UnrecordLetBinding(IdentifierAst const &name) -> void {
  // Remove a binding by matching it on the name. Closures use
  // this to hide the captures post-processing.
  LetBindings |= genex::actions::remove_if(
    [&name](auto const &sym) { return *sym->Name == name; });
  Reached |= genex::actions::remove_if(
    [&name](auto const *sym) { return *sym->Name == name; });
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::RemTypeSymbol(
  TypeIdentifierAst const &sym_name) -> Shared<TypeSymbol> {
  // Remove a type symbol from the symbol table.
  return InternalTable.TypeTable.Rem(&sym_name);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetAllVarSymbols(
  const bool exclusive, const bool sup_scope_search) const -> Vec<VariableSymbol*> {
  return AllSymbols<VariableSymbol>(
    *this, &SymbolTable::VarTable, exclusive, sup_scope_search);
}

auto spp::analyse::scopes::Scope::GetOwners() const -> Vec<VariableSymbol*> {
  // The table first, in its own order, so a scope's errors come as they did before displaced bindings were seen.
  auto owners = GetAllVarSymbols(true);
  for (auto *const sym : Reached) {
    if (not genex::contains(owners, sym)) { owners.emplace_back(sym); }
  }
  return owners;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetAllTypeSymbols(
  const bool exclusive, const bool sup_scope_search) const -> Vec<TypeSymbol*> {
  return AllSymbols<TypeSymbol>(
    *this, &SymbolTable::TypeTable, exclusive, sup_scope_search);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetAllNsSymbols(
  const bool exclusive) const -> Vec<NamespaceSymbol*> {
  // A namespace has no super scopes to search.
  return AllSymbols<NamespaceSymbol>(
    *this, &SymbolTable::NsTable, exclusive, false);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::HasVarSymbol(
  Opt<IdentifierAst const&> sym_name, const bool exclusive) const -> bool {
  // Check if getting the symbol returns nullptr or not.
  return FindVarSymbol(sym_name, exclusive) != nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::HasNsSymbol(
  Opt<IdentifierAst const&> sym_name, const bool exclusive) const -> bool {
  // Check if getting the symbol returns nullptr or not.
  return FindNsSymbol(sym_name, exclusive) != nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindVarSymbol(
  Opt<IdentifierAst const&> sym_name, const bool exclusive,
  const bool sup_scope_search) const -> VariableSymbol* {
  if (not sym_name) { return nullptr; }
  spp::utils::stats::Bump(spp::utils::stats::Counter::VarSymbolLookups);

  // If an identifier has been stamped with an identity, then
  // lookup the symbol by the stamped id. If found, return it.
  if (not exclusive and sym_name->StampedCompId() != nullptr) {
    if (auto *const canon = FindBoundVarSymbolById(sym_name->StampedCompId()); canon != nullptr) { return canon; }
  }
  const auto scope = this;

  // Get the symbol from the symbol table if it exists, then
  // try the parent scope and the ancestors (if exclusivity
  // allows for it). Then try the super scopes.
  auto sym = InternalTable.VarTable.Find(ToPtr(sym_name));
  if (sym == nullptr and not exclusive and scope->Parent != nullptr) {
    sym = scope->Parent->FindVarSymbol(sym_name, exclusive, sup_scope_search);
  }
  if (sym == nullptr and sup_scope_search) {
    sym = FindInSupScopesByName<VariableSymbol>(*scope, *sym_name);
  }

  // A name is what its "use" imported; what the scope itself
  // declares is the import.
  return sym != nullptr and not exclusive ? sym->UseTarget() : sym;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindBoundVarSymbolById(
  const CompId written) const -> VariableSymbol* {
  // Only a parameter has a symbol: get the variable symbol of
  // the generic parameter its identity names, then canon it into
  // this scope.
  auto *const param = written != nullptr and written->Kind == CompKey::Part::Param
    ? FindGnCompParamById(written->ParamId)
    : nullptr;
  return param != nullptr ? _CanonVar(*param) : nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindVarSymbolOutermost(
  Ast const &expr_written) const -> Pair<VariableSymbol*, Scope const*> {
  // "(x)" is "x" ("asts::Unparenthesised").
  auto const &expr = *asts::Unparenthesised(expr_written);
  if (IsRuntimeMemberAccess(expr)) {
    // Keep moving into the left-hand-side until there is
    // no left-hand-side: "a.b.c" becomes "a".
    auto adjusted_name = &expr;
    while (IsRuntimeMemberAccess(*adjusted_name) or IsDeref(*adjusted_name)) {
      adjusted_name = asts::Unparenthesised(*adjusted_name->To<PostfixExpressionAst>()->Lhs);
    }

    // Get the symbol (will be in this scope), and return
    // it with the scope.
    auto sym = FindVarSymbol(FromPtr(adjusted_name->To<IdentifierAst>()));
    return {sym, this};
  }

  if (IsStaticMemberAccess(expr)) {
    // This is possible with a left-hand-side type or
    // namespace.
    const auto postfix_expr = expr.As<PostfixExpressionAst>();
    const auto postfix_op = postfix_expr->Op->As<PostfixExpressionOperatorStaticMemberAccessAst>();

    // Type based left-hand-side, such as
    // "some_namespace::Type::static_member()"
    if (const auto type_lhs = postfix_expr->Operand().To<TypeAst>()) {
      const auto type_sym = FindTypeSymbol(FromPtr(type_lhs));
      if (type_sym == nullptr or type_sym->LinkedScope == nullptr) { return {nullptr, this}; }
      const auto var_sym = type_sym->LinkedScope->FindVarSymbol(FromPtr(postfix_op->Name.get()));
      return {var_sym, const_cast<Scope const*>(type_sym->LinkedScope)};
    }

    // Namespace based left-hand-side, such as
    // "a::b::c::my_function()"
    const auto namespace_scope = FindNsScope(*postfix_expr->Lhs);
    auto sym = namespace_scope ? namespace_scope->FindVarSymbol(FromPtr(postfix_op->Name.get()), true) : nullptr;
    return {sym != nullptr ? sym->UseTarget() : nullptr, namespace_scope};
  }

  // Identifiers or non-symbolic expressions can use the
  // normal lookup.
  auto sym = FindVarSymbol(FromPtr(expr.To<IdentifierAst>()));
  return {sym, this};
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindTypeSymbol(
  Opt<TypeAst const&> sym_name, const bool exclusive,
  const bool sup_scope_search) const -> TypeSymbol* {
  if (not sym_name) { return nullptr; }
  spp::utils::stats::Bump(spp::utils::stats::Counter::TypeSymbolLookups);

  // If a type has been stamped with an identity, then lookup
  // the symbol by the stamped id. If found, return it.
  if (not exclusive) {
    if (const auto found = FindByStamp(*this, *sym_name); found != nullptr) {
      spp::utils::stats::Bump(spp::utils::stats::Counter::TypeSymbolLookupsByStamp);
      return found;
    }

    // One held back is what it was recorded as, or not made yet: its
    // arguments mean nothing where a qualified name is looked in.
    if (const auto held = HeldBackIdOf(*sym_name); held != nullptr) { return FindTypeSymbolById(held); }
  }

  // Adjust the scope for the namespace of the type identifier
  // if there is one.
  auto scope = this;
  auto within = exclusive;
  auto sym_name_extracted = static_cast<TypeIdentifierAst const*>(nullptr);
  if (sym_name->IsTypeIdentifier()) {
    sym_name_extracted = sym_name->As<TypeIdentifierAst>();
  }
  else {
    auto [scope_, sym_name_extracted_, qualified] = ShiftForNamespacedType(*this, *sym_name);
    if (scope_ == nullptr) { return nullptr; }
    scope = scope_;
    sym_name_extracted = sym_name_extracted_;

    // What a namespace or a type is named to reach is its own (or a super
    // class's): never one declared around it.
    within = within or qualified;
  }

  // Re-try the stamped bind lookup now that the qualification
  // had been done by the scopes.
  if (not exclusive and sym_name_extracted != ToPtr(sym_name)) {
    if (const auto found = FindByStamp(*this, *sym_name_extracted); found != nullptr) { return found; }
  }

  // An instantiation is answered by identity alone: its template
  // and what its arguments resolve to from here, filed in the
  // template's instances, or nothing when it is not made yet.
  if (not sym_name_extracted->GnArgGroup->Args.empty()) {
    const auto [tmpl, id] = NamedInstance(*scope, *sym_name_extracted, within);
    if (id == nullptr) { return nullptr; }
    auto const *const made = tmpl->Instances->Find(id);
    return made != nullptr ? made->Symbol : nullptr;
  }

  // Get the symbol from the symbol table if it exists, then
  // try the parent scope and the ancestors (if exclusivity
  // allows for it). Then try the super scopes.
  auto sym = scope->InternalTable.TypeTable.Find(sym_name_extracted);
  if (sym == nullptr and not within and scope->Parent != nullptr) {
    sym = scope->Parent->FindTypeSymbol(*sym_name_extracted, exclusive, sup_scope_search);
  }
  if (sym == nullptr and sup_scope_search) {
    sym = FindInSupScopesByName<TypeSymbol>(*scope, *sym_name_extracted);
  }

  // An alias is read when it is first looked up.
  if (sym != nullptr and sym->Alias != nullptr and sym->Alias->Stmt != nullptr) {
    sym->Alias->Stmt->QueryWritten(*sym);
  }
  return sym;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindBoundTypeSymbolById(
  const TypeId type_id) const -> TypeSymbol* {
  // Lookup the symbol as if it were in this scope; find it
  // normally, and then canon it into the scope.
  if (type_id == nullptr or IsSelfTypeId(type_id)) { return nullptr; }
  const auto sym = FindTypeSymbolById(type_id);
  return sym != nullptr ? _CanonType(*sym) : nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindSelfSymbol(
  const bool exclusive) const -> TypeSymbol* {
  using asts::generate::common_types_precompiled::SELF_TYPE;
  return FindTypeSymbol(FromPtr(SELF_TYPE.get()), exclusive);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindHeadSymbol(
  TypeAst const &type, const bool exclusive) const -> TypeSymbol* {
  // To find the symbol for the head of a type, strip the
  // generics, find the stripped symbol, and pass through
  // the "exclusive" flag. Todo: Rename to "FindTemplateSymbol".
  return FindTypeSymbol(FromPtr(type.WithoutGns().get()), exclusive);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindNsSymbol(
  Opt<IdentifierAst const&> sym_name, const bool exclusive) const -> NamespaceSymbol* {
  // Get the symbol from the symbol table if it exists.
  if (not sym_name) { return nullptr; }
  const auto scope = this;
  auto sym = InternalTable.NsTable.Find(ToPtr(sym_name));

  // If the symbol doesn't exist, and this is a non-exclusive
  // search, check the parent scope.
  if (sym == nullptr and not exclusive and scope->Parent != nullptr) {
    sym = scope->Parent->FindNsSymbol(sym_name, exclusive);
  }

  // Return the found symbol, or nullptr.
  return sym;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::ReadIn(const TypeId written) const -> TypeId {
  // If the type id doesn't hold any generic parameters under
  // it, then there is no changes to be made, so early return.
  if (written == nullptr) { return nullptr; }
  if (not DoesTypeIdNameAnyGnParams(written)) { return written; }

  // Given the existing type id (written), and what this scope
  // binds the parameters it names to, call the internal
  // substitution function.
  return SubstituteTypeId(written, _BindingsOf(ParamsNamedBy(written)));
}

auto spp::analyse::scopes::Scope::HeldBackIdOf(TypeAst const &type) const -> TypeId {
  const auto stamp = type.LastTypePart()->StampedTypeId();
  return stamp != nullptr and stamp->HasUnevaluated ? SettledTypeId(ReadIn(stamp)) : nullptr;
}

auto spp::analyse::scopes::Scope::ReadCompIn(const CompId written) const -> CompId {
  // The parameters it names, each replaced by what this scope binds it to: its comp parameters, and those of a type it
  // names a constant through ("Box[T]::n"), as "ReadIn".
  if (written == nullptr) { return nullptr; }
  auto const &params = ParamsNamedBy(written);
  if (params.IsEmpty()) { return written; }
  return SubstituteCompId(written, _BindingsOf(params));
}

auto spp::analyse::scopes::Scope::_BindingsOf(TypeIdParams const &params) const -> GenericSubst {
  auto subst = GenericSubst();

  // For every type parameter, get the type symbol for each
  // generic parameter id, and canon it into this scope. No
  // change in symbol => continue looping.
  for (const auto gn_param_id : params.TypeParams) {
    const auto param = FindGnTypeParamById(gn_param_id);
    const auto binding = param != nullptr ? _CanonType(*param) : nullptr;
    if (binding == nullptr or binding == param) { continue; }

    // Map the new type symbol from the canon process into a
    // type id. If we have a type id match, continue the loop
    // too as it isn't a true change.
    const auto bound = TypeIdOfSymbol(*binding);
    if (bound == nullptr) { continue; }
    auto const &head = HeaderOf(bound);
    const auto is_itself = head.Kind == TypeKey::Tag::TypeParam and head.TypeParamId == gn_param_id;
    if (is_itself) { continue; }

    // Record the type id -> type id substitution into the
    // type params map on the overall substitution (a pack's
    // binding is its list).
    subst.Bind(gn_param_id, bound);
  }

  // For every comp parameter, get the comp symbol for each
  // generic parameter id, and canon it into this scope. No
  // change in symbol => continue looping.
  for (const auto comp : params.CompParams) {
    const auto param = FindGnCompParamById(comp);
    const auto binding = param != nullptr ? _CanonVar(*param) : nullptr;
    if (binding == nullptr or binding == param) { continue; }

    // Map the new var symbol from the canon process into a
    // comp id. If we have a comp id match, continue the loop
    // too as it isn't a true change.
    const auto bound = CompIdOfSymbol(*binding);
    if (bound == ParamCompId(comp)) { continue; }

    // Record the comp id -> comp id substitution into the
    // comp params map on the overall substitution (a pack's
    // binding is its list).
    subst.Bind(comp, bound);
  }

  return subst;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindTypeSymbolById(const TypeId id) const -> TypeSymbol* {
  if (id == nullptr or id->HasUnresolved) { return nullptr; }

  // Branch on the kind of the identity's head ("HeaderOf"); its
  // symbol is the class, or the template ("Vec" for the head
  // of "Vec[T=Str]").
  auto const &head = HeaderOf(id);
  const auto ptr = head.Symbol();
  switch (head.Kind) {
    // If the instance key was built off of a symbol directly,
    // just return the symbol.
    case TypeKey::Tag::Symbol:
      return ptr;

    // For a type parameter, build the type symbol based on the
    // generic parameter id; "Self" (0) is what this scope's
    // "Self" symbol is bound to.
    case TypeKey::Tag::TypeParam: {
      if (head.TypeParamId != 0) { return FindGnTypeParamById(head.TypeParamId); }
      const auto self = FindSelfSymbol();
      return self != nullptr ? self->AsBound() : nullptr;
    }

    // For a generic instantiation (a variant included), find the
    // actual instantiation based on the type id.
    case TypeKey::Tag::Inst: {
      auto const *const made = ptr->Instances != nullptr ? ptr->Instances->Find(BareOf(id)) : nullptr;
      return made != nullptr ? made->Symbol : nullptr;
    }

    // Unreachable state.
    default:
      return nullptr;
  }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::DepthDiff(Opt<Scope const&> scope) const -> sys::ssize_t {
  // Create an internal function to call recursively with
  // a counter.
  auto func = [](this auto &&self, Scope const *source, Scope const *target, const sys::ssize_t depth) -> sys::ssize_t {
    if (source == target) { return depth; }
    for (auto const *sup_scope : source->GetDirectSupScopes()) {
      if (const auto result = self(sup_scope, target, depth + 1z); result >= 0z) {
        return result;
      }
    }
    return -1;
  };

  return func(this, ToPtr(scope), 0z);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::NsPath() const -> Vec<IdentifierAst const*> {
  auto out = Vec<IdentifierAst const*>();
  for (auto const *s = this; s != nullptr and s->Parent != nullptr; s = s->Parent) {
    if (const auto ns = get_if<ScopeIdentifierName>(&s->Name); ns != nullptr) { out.emplace_back(ns->Name.get()); }
  }
  genex::actions::reverse(out);
  return out;
}

auto spp::analyse::scopes::Scope::IsWithin(Scope const &outer) const -> bool {
  for (auto const *s = this; s != nullptr; s = s->Parent) {
    if (s == &outer) { return true; }
  }
  return false;
}

auto spp::analyse::scopes::Scope::GetAncestors() const -> Vec<Scope const*> {
  // Get all ancestor scopes, including this scope, and the
  // global scope.
  auto scopes = Vec<Scope const*>();
  for (auto scope = this; scope != nullptr; scope = scope->Parent) {
    scopes.emplace_back(scope);
  }
  return scopes;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetParentModule() -> Scope* {
  return ParentModuleOf(*this);
}

auto spp::analyse::scopes::Scope::GetParentModule() const -> Scope const* {
  return ParentModuleOf(*this);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetTopLevelParentModule() -> Scope* {
  return TopLevelParentModuleOf(*this);
}

auto spp::analyse::scopes::Scope::GetTopLevelParentModule() const -> Scope const* {
  return TopLevelParentModuleOf(*this);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindEnclosingSelfType() const -> Shared<TypeAst> {
  // If we are already in a module scope, there is no self
  // type. Easy shortcut (and downstream error prevention).
  auto current_scope = this;
  if (holds_alternative<ScopeIdentifierName>(current_scope->Name)) {
    return nullptr;
  }

  // Escape a closure's scope to where it was written, for the Self type. Prefer using the "Self" symbol type first.
  if (current_scope->LexicalParent != nullptr) {
    current_scope = current_scope->LexicalParent;
  }

  // Inside a template, "Self" is the template over its own
  // parameters ("TypeSymbol::GnSelfName"): Vec => Vec[T=T].
  if (const auto self_sym = current_scope->FindSelfSymbol();
    self_sym != nullptr and self_sym->LinkedSymbol() != self_sym) {
    return self_sym->LinkedSymbol()->GnSelfName();
  }

  // Each step goes up the tree: a closure's lexical parent is an ancestor of where it was written, so no walk
  // comes back to a scope.
  while (true) {
    // Escape closure scopes for the Self type.
    if (current_scope->LexicalParent != nullptr) {
      current_scope = current_scope->LexicalParent;
      continue;
    }

    // Nothing above this scope, so nothing encloses it.
    if (current_scope->Parent == nullptr) { return nullptr; }

    // Only get a scope right under the module scope.
    if (not holds_alternative<ScopeIdentifierName>(current_scope->Parent->Name)) {
      current_scope = current_scope->Parent;
      continue;
    }

    // The walk lands on whatever ast owns the scope under
    // the module, which is not always one that declares a
    // type - a module-level type statement or function owns
    // one too, and neither encloses a "Self".
    return current_scope->AstNode != nullptr
      ? AstNameOrNull(*current_scope->AstNode)
      : nullptr;
  }
  return nullptr;
}

auto spp::analyse::scopes::Scope::_AttachSups() const -> void {
  if (utils::on_demand::CanReadSups()) { utils::sup_attachment::AttachOnRead(*this); }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::GetSupScopes() const -> SupScopeList {
  // Get all super scopes, recursively, yielding each one once.
  // Use the cache if available, saving on a massive number of
  // allocations.
  spp::utils::stats::Bump(spp::utils::stats::Counter::SupScopeWalks);
  const auto edits = SupEditCount();
  if (_SupScopesCache != nullptr) {
    // Valid while nothing on it (this scope included) was edited after the walk began: a scope newly reachable is
    // reached only through one that was. With no edit anywhere since, that needs no check. A scope on it not settled
    // yet, once super scopes can be read ("CanReadSups"), is stale too: the walk is what attaches it, or notes it
    // read half matched.
    const auto unedited = [this](Scope const *s) {
      return s->_SupsVersion <= _SupScopesGen and (s->Sups == SupsState::kSettled or not utils::on_demand::CanReadSups());
    };
    if ((_SupScopesGen == edits and not _SupScopesHalf) or (unedited(this) and genex::all_of(*_SupScopesCache, unedited))) {
      _SupScopesGen = edits;
      _SupScopesHalf = false;
      spp::utils::stats::Bump(spp::utils::stats::Counter::SupScopeWalksCached);
      return SupScopeList(_SupScopesCache);
    }
  }

  // The function for walking scopes; it involves walking the
  // direct sup-scopes of a type, and then recursively walking
  // the sup-scopes' sup-scopes, etc.
  auto scopes = Vec<Scope*>();
  auto seen = Set<Scope const*>();
  const auto walk = [&](this auto &&self, Scope const &from) -> void {
    for (const auto sup_scope : from.GetDirectSupScopes()) {
      if (not seen.insert(sup_scope).second) { continue; }
      scopes.push_back(sup_scope);
      self(*sup_scope);
    }
  };
  walk(*this);

  // Cache the result given we didn't use the cache if we reach
  // this point. A new list replaces the old one rather than
  // overwriting it, so the answers handed out stay intact.
  // Stamped with the count the walk began at: a scope it attached on the way ("AttachOnRead") is newer, so
  // the next call walks again. A walk finding the list it already holds keeps that one, so its "Token" stands and
  // the caches keyed on it keep their answers (most walks after an edit find the same list).
  if (_SupScopesCache == nullptr or *_SupScopesCache != scopes) {
    _SupScopesCache = MakeShared<Vec<Scope*> const>(std::move(scopes));
  }
  _SupScopesGen = edits;
  const auto half = [](Scope const *s) { return s->Sups == SupsState::kMatching; };
  _SupScopesHalf = half(this) or genex::any_of(*_SupScopesCache, half);
  return SupScopeList(_SupScopesCache);
}

auto spp::analyse::scopes::Scope::EditSups(
  const FuncRef<void(Vec<Scope*> &)> edit) -> void {
  edit(_DirectSupScopes);
  _SupsVersion = ++_SupEditCount;
  BumpTypeStructureGeneration();
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindNsScope(
  const Span<IdentifierAst const* const> parts) const -> Scope const* {
  // Starting from this scope (acting current scope), find each
  // part in the list, ["a", "b", "c"] from the below example,
  // moving towards the most nested scope.
  // Only the first part is looked for outwards.
  auto scope = this;
  for (auto const &[i, part] : parts | genex::views::enumerate) {
    const auto sym = scope->FindNsSymbol(FromPtr(part), i > 0);
    if (sym == nullptr) { return nullptr; }
    scope = sym->LinkedScope;
  }
  return scope;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FindNsScope(
  ExpressionAst const &postfix_ast) const -> Scope const* {
  // A static member access like "a::b::c" is stored as "(a::b)::c": find
  // the scope its left side names, then the last part in that. Any other
  // postfix ("f()::c", "a.b::c") makes it a value, not a namespace path.
  if (const auto postfix = postfix_ast.To<PostfixExpressionAst>()) {
    const auto ns_op = postfix->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>();
    if (ns_op == nullptr) { return nullptr; }
    const auto lhs_scope = FindNsScope(*postfix->Lhs);
    if (lhs_scope == nullptr) { return nullptr; }
    const auto sym = lhs_scope->FindNsSymbol(FromPtr(ns_op->Name.get()), true);
    return sym != nullptr ? sym->LinkedScope : nullptr;
  }

  // The innermost left side names the first part ("a"), looked up here; a
  // left side that is not an identifier starts the path here.
  if (const auto ident = postfix_ast.To<IdentifierAst>()) {
    const auto sym = FindNsSymbol(FromPtr(ident));
    return sym != nullptr ? sym->LinkedScope : nullptr;
  }
  return this;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::NameAsString() const -> Str {
  // Identifier based scope name (get the "std::string"
  // field via the "ToString()" call).
  if (holds_alternative<ScopeIdentifierName>(Name)) {
    auto const name_as_id = get<ScopeIdentifierName>(Name).Name;
    return name_as_id->ToString();
  }

  // TypeIdentifier based scope name (get the "std::string"
  // creation from the "ToString()" call).
  if (holds_alternative<ScopeTypeIdentifierName>(Name)) {
    auto const name_as_type = get<ScopeTypeIdentifierName>(Name).Name;
    return name_as_type->ToString();
  }

  // Block name (already contains a std::string), so copy
  // it out.
  auto const name_as_block_name = get<ScopeBlockName>(Name).Name;
  return name_as_block_name;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::_CanonType(TypeSymbol &sym) const -> TypeSymbol* {
  // A generic parameter, or a binding of one, is the binding
  // of that parameter here.
  if (const auto param = sym.ParamId(); param != 0) {
    const auto binding = BindingOf(*this, sym, param, [](Scope const &scope, const std::uint64_t id) {
      return scope.InternalTable.TypeTable.FindByParam(id);
    });
    return binding;
  }

  // A closed class names the same type from anywhere; there are
  // no generics that can be canonical-ised.
  if (sym.Kind == TypeKind::Cls and sym.Alias == nullptr and sym.IsConcrete) { return &sym; }

  // An open instantiation is its identity read through this
  // scope's bindings ("ReadIn"): the instantiation filed under
  // that.
  if (sym.InstanceOf != nullptr and sym.Kind == TypeKind::Cls) {
    return sym.Id != nullptr ? FindTypeSymbolById(ReadIn(sym.Id)) : nullptr;
  }

  // An alias declared in a generic block has a copy per
  // instantiation of the block, its target read through that
  // instantiation's bindings ("MakeSupInstance"): the copy
  // this scope reaches is the one it means. Copies share their
  // statement, which is how one is told from another alias of
  // that name (a "use" of it shares its name node, but is a
  // statement of its own).
  if (sym.Alias != nullptr) {
    const auto here = FindHeadSymbol(*sym.Name);
    return here != nullptr and here->Alias != nullptr and here->Alias->Stmt == sym.Alias->Stmt ? here : &sym;
  }

  // Anything else names itself from anywhere: a template (only
  // its written identity, the stripped head of a name written
  // with arguments, brings one here), a mock, a class or alias
  // with nothing to re-read.
  return &sym;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::_CanonVar(VariableSymbol &sym) const -> VariableSymbol* {
  // Like the canon type function, without the template, alias, and
  // open vs closed type logic.
  const auto param = sym.ParamId();
  if (param == 0) { return nullptr; }
  return BindingOf(*this, sym, param, [](Scope const &scope, const std::uint64_t id) {
    return scope.InternalTable.VarTable.FindByParam(id);
  });
}

SPP_MOD_END
