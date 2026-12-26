module;
#include <spp/macros.hpp>

module spp.asts.mixins.type_inferrable_ast;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::mixins::TypeInferrableAst::TypeInferrableAst() = default;
spp::asts::mixins::TypeInferrableAst::~TypeInferrableAst() = default;

auto spp::asts::mixins::TypeInferrableAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  return meta.Facts->Lowered.Of(dynamic_cast<Ast const&>(*this))->InferTypeRef(sm, meta);
}

auto spp::asts::mixins::TypeInferrableAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  const auto site = dynamic_cast<Ast const*>(this);
  if (site != nullptr) {
    if (const auto lowered = meta.Facts->Lowered.Find(*site)) { return (*lowered)->InferType(sm, meta); }
  }

  // The resolved type's name, placed at this expression rather
  // than where its class is declared, so a message pointing at
  // the type points here.
  auto type = InferTypeRef(sm, meta).AstIn(*sm.CurrentScope);
  return type != nullptr and site != nullptr
    ? TypeAst::WithSourceSpanAt(std::move(type), *site)
    : type;
}

SPP_MOD_END
