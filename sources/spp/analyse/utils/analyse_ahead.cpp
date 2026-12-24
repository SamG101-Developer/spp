module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.analyse_ahead;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, Ast);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);

auto spp::analyse::utils::analyse_ahead::AnalyseAhead(
  const Progress progress, Ast const &site, Opt<Scope&> in, ScopeManager const &sm, CompilerMetaData const &meta,
  FuncRef<void(ScopeManager &, CompilerMetaData &)> analyse) -> void {
  IMPORT_UTILS;
  if (progress == Progress::kDone) { return; }
  RaiseIf<SppCompTimeConstantError>(progress == Progress::kRunning, ERR_ARGS(site));

  auto tm = sm.NewManagerAt(in);
  auto own_meta = CompilerMetaData();
  own_meta.CurrentStage = CompilerStage::kAnalyseSemantics;
  own_meta.IsTestHarness = meta.IsTestHarness;
  analyse(tm, own_meta);
}
