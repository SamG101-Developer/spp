module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.subroutine_prototype_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.type_predicates;
import spp.asts.annotation_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::SubroutinePrototypeAst::SubroutinePrototypeAst(
  decltype(Annotations) &&annotations,
  decltype(TokCmp) &&tok_cmp,
  decltype(TokFun) &&tok_fun,
  decltype(Name) name,
  decltype(GnParamGroup) &&generic_param_group,
  decltype(FnParamGroup) &&param_group,
  decltype(TokArrow) &&tok_arrow,
  decltype(ReturnType) return_type,
  decltype(Impl) &&impl) :
  FunctionPrototypeAst(
    std::move(annotations), std::move(tok_cmp), std::move(tok_fun), std::move(name),
    std::move(generic_param_group), std::move(param_group), std::move(tok_arrow),
    std::move(return_type), std::move(impl)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokFun, lex::SppTokenType::KW_FUN, "fun");
}

spp::asts::SubroutinePrototypeAst::~SubroutinePrototypeAst() = default;

auto spp::asts::SubroutinePrototypeAst::Clone() const -> Unique<Ast> {
  return _CloneWithImpl(AstClone(Impl));
}

auto spp::asts::SubroutinePrototypeAst::CloneSignature() const -> Unique<FunctionPrototypeAst> {
  return _CloneWithImpl(nullptr);
}

auto spp::asts::SubroutinePrototypeAst::_CloneWithImpl(
  decltype(Impl) &&impl) const -> Unique<SubroutinePrototypeAst> {
  IMPORT_UTILS;
  // A signature-only clone (an instantiation) takes no copy of the template's body snapshot.
  const auto with_body = impl != nullptr;
  auto ast = MakeUnique<SubroutinePrototypeAst>(
    AstCloneVec(Annotations),
    AstClone(TokCmp),
    AstClone(TokFun),
    AstClone(Name),
    AstClone(GnParamGroup),
    AstClone(FnParamGroup),
    AstClone(TokArrow),
    AstClone(ReturnType),
    std::move(impl));
  _CloneStateInto(*ast, with_body);
  return ast;
}

auto spp::asts::SubroutinePrototypeAst::_AfterBody(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Check for a void return type.
  const auto is_void = type_predicates::IsTypeVoid(
    TypeRef::Of(*ReturnType, *sm->CurrentScope), *sm->CurrentScope);

  // Check there is a return statement at the end (for non-void
  // functions).
  const auto final_member = Impl->FinalMember();
  const auto annotation_blocks_ret = FfiAnnotation or BuiltinAnnotation or AbstractAnnotation;

  // A body that never reaches its end ("ret", "abort()", a loop
  // with no way out, a "case" every branch of which does one of
  // those) needs no value there.
  const auto body_diverges = Impl->Diverges(sm, meta);
  RaiseIf<SppFunctionSubroutineMissingReturnStatementError>(
    not is_void and not annotation_blocks_ret and not body_diverges,
    ERR_ARGS(*final_member, *ReturnType, *ReturnType));

  // Ffi functions cannot be generic, otherwise we get
  // multiple prototypes for the singular C function,
  // breaking C ABI compatibility.
  if (FfiAnnotation != nullptr) {
    const auto ffi_symbol = GetFfiSymbolName().value_or(Str());
    for (auto const *gn_param : GnParamGroup->Params | genex::views::ptr) {
      Raise<SppFfiGenericParameterError>(ERR_ARGS(*FfiAnnotation, *gn_param, StrView(ffi_symbol)));
    }
  }
}

auto spp::asts::SubroutinePrototypeAst::IsCoroutine() const -> bool {
  return false;
}

SPP_MOD_END
