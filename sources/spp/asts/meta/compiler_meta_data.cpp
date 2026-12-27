module;
#include <spp/macros.hpp>

module spp.asts.meta.compiler_meta_data;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::utils::body_facts, BodyFacts);

SPP_MOD_BEGIN
spp::asts::meta::CompilerMetaData::CompilerMetaData() :
  _OwnFacts(MakeShared<BodyFacts>()) {
  Facts = _OwnFacts.get();
}

auto spp::asts::meta::CompilerMetaData::ResetContext() -> void {
  const auto stage = CurrentStage;
  static_cast<FnContext&>(*this) = FnContext();
  static_cast<ExprContext&>(*this) = ExprContext();
  CurrentStage = stage;
  Facts = _OwnFacts.get();
}

auto spp::asts::meta::CompTimeCallArgs::Swap(
  CompTimeCallArgs &other)
  -> void {
  FnArgs.swap(other.FnArgs);
  GnTypeArgs.swap(other.GnTypeArgs);
  GnCompArgs.swap(other.GnCompArgs);
  GnCompValues.swap(other.GnCompValues);
}

auto spp::asts::meta::CompTimeCallArgs::Clear() -> void {
  FnArgs.clear();
  GnTypeArgs.clear();
  GnCompArgs.clear();
  GnCompValues.clear();
}

auto spp::asts::meta::CompilerMetaData::ClearAssignmentTarget() -> void {
  Value = nullptr;
  AssignmentTargetType = nullptr;
  FrameHome = nullptr;
}

auto spp::asts::meta::CompilerMetaData::EnterFn(
  Opt<TokenAst&> flavour, Shared<TypeAst> ret_type, Shared<TypeAst> source_ret_type, Scope &scope) -> void {
  EnclosingFnFlavour = ToPtr(flavour);
  EnclosingFnKind = flavour.has_value() and flavour->TokenType == lex::SppTokenType::KW_COR
    ? FnKind::kCoroutine
    : FnKind::kSubroutine;
  EnclosingFnRetType = std::move(ret_type);
  EnclosingFnSourceRetType = std::move(source_ret_type);
  ClosureRetJoin = nullptr;
  EnclosingFnScope = &scope;
  DefaultValueScope = nullptr;
}

auto spp::asts::meta::CompilerMetaData::Save(const bool heavy) -> void {
  // Copied into the slot's own buffers, where it has them.
  if (_Depth == _History.size()) { _History.emplace_back(); }
  auto &saved = _History[_Depth++];
  saved.Expr = *this;
  if (heavy) { saved.Fn = *this; }

  // Swapped, so that both sides keep their buffers: a move would
  // leave this one to allocate again.
  CompTimeCall.Swap(saved.CompTimeCall);
  CompTimeCall.Clear();
}

auto spp::asts::meta::CompilerMetaData::Restore(const bool heavy) -> void {
  // Moved out, as the slot is written again before it is next read.
  auto &saved = _History[--_Depth];
  static_cast<ExprContext&>(*this) = std::move(saved.Expr);
  if (heavy) { static_cast<FnContext&>(*this) = std::move(saved.Fn); }
  CompTimeCall.Swap(saved.CompTimeCall);
  saved.CompTimeCall.Clear();
}

spp::asts::meta::MetaGuard::MetaGuard(
  CompilerMetaData &meta,
  const bool heavy) :
  _Meta(&meta),
  _Heavy(heavy) {
  _Meta->Save(_Heavy);
}

spp::asts::meta::MetaGuard::~MetaGuard() {
  _Meta->Restore(_Heavy);
}

spp::asts::meta::CleanContextGuard::CleanContextGuard(
  CompilerMetaData &meta) :
  _Outer(meta, true) {
  meta.ResetContext();
}

SPP_MOD_END
