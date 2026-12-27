module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.held_back;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_generics;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.functions;
import spp.utils.ptr;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, Ast);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);

namespace spp::analyse::utils::held_back {
  /// What is left of one declaration, and where and when to run it.
  struct Held {
    Ast const *Decl;
    Scope *At;
    CompilerStage Stage;
    bool IsTestHarness;
    Func<void(ScopeManager &, CompilerMetaData &)> Settle;
  };

  static auto held = Vec<Held>();

  /// Settle the one at "index", unless it is already, or is being.
  static auto SettleAt(std::size_t index, ScopeManager const &sm) -> void;

  /// "MakeInHeader".
  static auto in_header = false;
}

auto spp::analyse::utils::held_back::SettleAt(
  const std::size_t index, ScopeManager const &sm) -> void {
  const auto at = std::move(held[index]);
  held[index].Decl = nullptr;
  if (at.Decl == nullptr) { return; }
  auto tm = sm.NewManagerAt(FromPtr(at.At));
  auto meta = CompilerMetaData();
  meta.CurrentStage = at.Stage;
  meta.IsTestHarness = at.IsTestHarness;
  at.Settle(tm, meta);
}

auto spp::analyse::utils::held_back::CanHoldBack() -> bool {
  return not in_header and not comp_generics::IsEvaluatingStage();
}

auto spp::analyse::utils::held_back::IsPending(
  const TypeId id) -> bool {
  return id != nullptr and id->HasUnevaluated and CanHoldBack();
}

auto spp::analyse::utils::held_back::IsPending(
  const CompId id) -> bool {
  return id != nullptr and id->HasUnread and CanHoldBack();
}

auto spp::analyse::utils::held_back::MakeInHeader(
  const bool is_header) -> spp::utils::functions::ScopedAssign<bool> {
  return spp::utils::functions::ScopedAssign(in_header, in_header or is_header);
}

auto spp::analyse::utils::held_back::HoldBack(
  Ast const &decl, Scope &scope, CompilerMetaData const &meta,
  Func<void(ScopeManager &, CompilerMetaData &)> settle) -> void {
  held.emplace_back(Held{&decl, &scope, meta.CurrentStage, meta.IsTestHarness, std::move(settle)});
}

auto spp::analyse::utils::held_back::Settle(
  Ast const &decl, ScopeManager const &sm) -> void {
  for (auto i = 0uz; i < held.size(); ++i) {
    if (held[i].Decl == &decl) { SettleAt(i, sm); }
  }
}

auto spp::analyse::utils::held_back::SettleAll(
  ScopeManager const &sm) -> void {
  // By index: settling one can hold back another.
  for (auto i = 0uz; i < held.size(); ++i) { SettleAt(i, sm); }
  held.clear();
}

auto spp::analyse::utils::held_back::Clear() -> void {
  held.clear();
}
