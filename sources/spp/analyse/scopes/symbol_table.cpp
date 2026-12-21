module;
#include <spp/macros.hpp>

module spp.analyse.scopes.symbol_table;
import spp.analyse.scopes.symbols;
import spp.asts.identifier_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;
import spp.utils.interner;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, NamespaceSymbol);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, TypeIdentifierAst);

namespace spp::analyse::scopes {
  /// For an IdentifierAst, get the interned id, optimal for
  /// comparisons.
  /// "Self" interned: the key "FindSelf" keeps track of.
  static auto SelfNameId() -> spp::utils::InternedId;

  SPP_ATTR_ALWAYS_INLINE static auto SymbolKey(
    IdentifierAst const &sym_name) noexcept -> spp::utils::InternedId;

  /// For a TypeIdentifierAst, its interned name (filed and looked up without generic arguments).
  SPP_ATTR_ALWAYS_INLINE static auto SymbolKey(
    TypeIdentifierAst const &sym_name) noexcept -> spp::utils::InternedId;
}

auto spp::analyse::scopes::SelfNameId() -> spp::utils::InternedId {
  static const auto id = spp::utils::Intern("Self");
  return id;
}

SPP_ATTR_ALWAYS_INLINE auto spp::analyse::scopes::SymbolKey(
  IdentifierAst const &sym_name) noexcept -> spp::utils::InternedId {
  return sym_name.NameId();
}

SPP_ATTR_ALWAYS_INLINE auto spp::analyse::scopes::SymbolKey(
  TypeIdentifierAst const &sym_name) noexcept -> spp::utils::InternedId {
  return sym_name.NameId();
}

SPP_MOD_BEGIN
template <typename I, typename S>
spp::analyse::scopes::IndividualSymbolTable<I, S>::IndividualSymbolTable() = default;

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::IndexParam(
  S *sym) -> void {
  // A binding outranks the parameter it binds, which a cloned table may also hold. A namespace is neither.
  if constexpr (std::is_same_v<S, NamespaceSymbol>) { return; }
  else {
    const auto id = sym->ParamId();
    if (id == 0) { return; }
    auto &slot = _ByParam[id];
    if (slot == nullptr or sym->BindsParamId != 0 or slot->BindsParamId == 0) { slot = sym; }
  }
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::UnindexParam(
  S const *sym) -> void {
  if constexpr (std::is_same_v<S, NamespaceSymbol>) { return; }
  else {
    const auto id = sym->ParamId();
    if (id == 0) { return; }
    const auto it = _ByParam.find(id);
    if (it == _ByParam.end() or it->second != sym) { return; }
    _ByParam.erase(it);
    for (auto const &[_, other] : _Table) {
      if (other.get() != sym and other->ParamId() == id) { IndexParam(other.get()); }
    }
  }
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::ReindexParams() -> void {
  _ByParam.clear();
  for (auto const &[_, sym] : _Table) { IndexParam(sym.get()); }
  if constexpr (std::is_same_v<S, TypeSymbol>) {
    const auto it = _Table.find(SelfNameId());
    _Self = it != _Table.end() ? it->second.get() : nullptr;
  }
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::FindByParam(
  const std::uint64_t id) const -> S* {
  const auto it = _ByParam.find(id);
  return it != _ByParam.end() ? it->second : nullptr;
}

template <typename I, typename S>
spp::analyse::scopes::IndividualSymbolTable<I, S>::~IndividualSymbolTable() = default;

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::ShallowCopyFrom(
  IndividualSymbolTable const &that) -> void {
  // Copying the map copies the shared pointers, so both
  // tables name the same symbol objects.
  _Table = that._Table;
  _ByParam = that._ByParam;
  _Self = that._Self;
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::DeepCopyFrom(
  IndividualSymbolTable const &that) -> void {
  // Copy each symbol that a substitution goes on to rewrite,
  // so that neither table can be changed through the other,
  // and share the rest - most of a template's symbols mean
  // the same thing from inside every instantiation of it.
  _Table = {};
  _Table.reserve(that._Table.size());
  for (auto const &[k, v] : that._Table) {
    _Table.emplace(k, v->NeedsDeepCopy() ? MakeShared<S>(*v) : v);
  }
  ReindexParams();
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::Add(
  I const *sym_name, Shared<S> const &sym) -> void {
  // Add a symbol to the table, keyed heterogeneously so that
  // nothing is materialised for the find.
  const auto key = SymbolKey(*sym_name);
  auto it = _Table.find(key);
  if (it != _Table.end()) {
    UnindexParam(it->second.get());
    it->second = sym;
  }
  else {
    _Table.emplace(key, sym);
  }
  IndexParam(sym.get());
  if constexpr (std::is_same_v<S, TypeSymbol>) {
    if (key == SelfNameId()) { _Self = sym.get(); }
  }
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::Rem(
  I const *sym_name) -> Shared<S> {
  // Remove a symbol from the table.
  auto it = _Table.find(SymbolKey(*sym_name));
  if (it != _Table.end()) {
    auto sym = it->second;
    _Table.erase(it);
    UnindexParam(sym.get());
    if (sym.get() == _Self) { _Self = nullptr; }
    return sym;
  }
  return nullptr;
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::Find(
  I const *sym_name) const -> S* {
  // Get a symbol from the table, borrowed rather than owned,
  // so a lookup costs no refcount traffic.
  if (sym_name == nullptr) { return nullptr; }
  if (_Table.empty()) { return nullptr; }
  auto ptr = _Table.find(SymbolKey(*sym_name));
  return ptr != _Table.end() ? ptr->second.get() : nullptr;
}

template <typename I, typename S>
auto spp::analyse::scopes::IndividualSymbolTable<I, S>::GetAll() const -> Vec<S*> {
  // Generate all symbols in the table.
  return _Table
    | genex::views::transform([](auto const &pair) { return pair.second.get(); })
    | genex::to<Vec>();
}

spp::analyse::scopes::SymbolTable::SymbolTable() = default;

spp::analyse::scopes::SymbolTable::~SymbolTable() = default;

auto spp::analyse::scopes::SymbolTable::ShallowCopyFrom(
  SymbolTable const &that) -> void {
  // Share the symbols of every table.
  NsTable.ShallowCopyFrom(that.NsTable);
  TypeTable.ShallowCopyFrom(that.TypeTable);
  VarTable.ShallowCopyFrom(that.VarTable);
}

auto spp::analyse::scopes::SymbolTable::DeepCopyFrom(
  SymbolTable const &that) -> void {
  // Copy the symbols of every table.
  NsTable.DeepCopyFrom(that.NsTable);
  TypeTable.DeepCopyFrom(that.TypeTable);
  VarTable.DeepCopyFrom(that.VarTable);
}

CLANG_STRICT_TEMPLATE_FULLY_QUALIFIED_INSTANTIATION
template class spp::analyse::scopes::IndividualSymbolTable<IdentifierAst, NamespaceSymbol>;
template class spp::analyse::scopes::IndividualSymbolTable<TypeIdentifierAst, TypeSymbol>;
template class spp::analyse::scopes::IndividualSymbolTable<IdentifierAst, VariableSymbol>;
SPP_MOD_END
