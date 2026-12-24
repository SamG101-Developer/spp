module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.utils.comp_value;
import spp.analyse.scopes.scope;
import spp.asts.expression_ast;
import spp.asts.operand_ref_ast;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);

SPP_MOD_BEGIN
spp::asts::utils::CompValue::CompValue(
  Shared<ExpressionAst> written) :
  Written(std::move(written)) {}

auto spp::asts::utils::CompValue::Settle(
  Shared<ExpressionAst> value) -> void {
  _Settled = std::move(value);
}

auto spp::asts::utils::CompValue::ShareFrom(
  Scope &scope) -> void {
  OperandRefAst::ShareFrom(_Settled != nullptr ? _Settled : Written, scope);
}

auto spp::asts::utils::CompValue::Get() const -> Shared<ExpressionAst> const& {
  return _Settled != nullptr ? _Settled : Written;
}

auto spp::asts::utils::CompValue::Clone() const -> CompValue {
  auto copy = CompValue(AstCloneShared(Written));
  copy._Settled = AstCloneShared(_Settled);
  return copy;
}

SPP_MOD_END
