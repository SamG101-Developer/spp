module;
#include <spp/macros.hpp>

module spp.asts.local_variable_destructure_attribute_binding_ast;
import spp.asts.identifier_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LocalVariableDestructureAttributeBindingAst::LocalVariableDestructureAttributeBindingAst(
  decltype(Name) name,
  decltype(Val) &&val) :
  Name(std::move(name)),
  Val(std::move(val)) {
}

spp::asts::LocalVariableDestructureAttributeBindingAst::~LocalVariableDestructureAttributeBindingAst() = default;

auto spp::asts::LocalVariableDestructureAttributeBindingAst::PosStart() const -> std::size_t {
  // Use the name.
  return Name->PosStart();
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::PosEnd() const -> std::size_t {
  // Use the val.
  return Val->PosEnd();
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<LocalVariableDestructureAttributeBindingAst>(
    AstCloneShared(Name),
    AstClone(Val));
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Name).append(" = ");
  SPP_STRING_APPEND(Val);
  SPP_STRING_END;
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::BindsByMove() const -> bool {
  // "x=<pattern>" and "x as y" bind whatever their value pattern binds.
  return Val != nullptr and Val->BindsByMove();
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::ExtractName() const -> Shared<IdentifierAst> {
  // Return the direct name of this attribute binding => this is the attribute being bound.
  return Name;
}

auto spp::asts::LocalVariableDestructureAttributeBindingAst::BoundNames() const -> Vec<IdentifierAst const*> {
  // "x=(a, b)" binds what its value pattern does.
  return Val->BoundNames();
}

SPP_MOD_END
