module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.default_values;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.expr_parts;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.declared_type;
import spp.lex.tokens;
import spp.utils.functions;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);

namespace spp::analyse::utils::default_values {
  /// "(|| -> type { body })()".
  static auto CallOfClosure(
    Unique<asts::ExpressionAst> &&body, Shared<asts::TypeAst> type) -> Unique<asts::ExpressionAst>;
}

auto spp::analyse::utils::default_values::CallOfClosure(
  Unique<asts::ExpressionAst> &&body, Shared<asts::TypeAst> type) -> Unique<asts::ExpressionAst> {
  using namespace spp::asts;
  const auto bar = [pos = body->PosStart()] {
    return TokenAst::NewEmpty(lex::SppTokenType::TK_VERTICAL_BAR, "|", pos);
  };
  auto params = MakeUnique<FunctionParameterGroupAst>(
    nullptr, Vec<Unique<FunctionParameterAst>>(), nullptr);
  auto closure = MakeUnique<ClosureExpressionAst>(
    nullptr, MakeUnique<ClosureExpressionParameterAndCaptureGroupAst>(bar(), std::move(params), nullptr, bar()),
    nullptr, std::move(type), std::move(body));
  return MakeUnique<PostfixExpressionAst>(
    std::move(closure), MakeUnique<PostfixExpressionOperatorFunctionCallAst>(nullptr, nullptr, nullptr));
}

auto spp::analyse::utils::default_values::AnalyseDefault(
  asts::ExpressionAst const &written, Shared<asts::TypeAst> const &type, scopes::Scope const &declared_in,
  scopes::ScopeManager const &sm, asts::meta::CompilerMetaData &meta,
  Opt<scopes::GenericSubst> const &bindings) -> Unique<asts::ExpressionAst> {
  using namespace spp::analyse::errors;

  // The same default, read the same way, takes itself again every time.
  auto &running = sm.Tree().RunningDefaults;
  auto taken = RunningDefault{&written, &declared_in, bindings};
  if (const auto first = genex::find(running, taken); first != running.end()) {
    auto through = Vec<asts::Ast const*>();
    for (auto it = std::next(first); it != running.end(); ++it) { through.emplace_back(it->Written); }
    Raise<SppDefaultValueTakesItselfError>(ERR_ARGS(written, through));
  }
  running.emplace_back(std::move(taken));
  struct Guard {
    Vec<RunningDefault> &Running;
    ~Guard() { Running.pop_back(); }
  } _running_guard{running};

  const auto _meta_guard = asts::meta::MetaGuard(meta);
  meta.DefaultValueScope = &declared_in;
  meta.ReturnTypeOverloadResolverType = nullptr;
  meta.ClearAssignmentTarget();
  meta.AssignmentTargetType = bindings.has_value()
    ? type_resolution::ReadType(*type, ExprSubst::In(declared_in, *bindings))
    : type;

  // A scope of its own, which shows what it declares. It stands for
  // the scope around it, so it has its ast, but is not one of its
  // children: those are copied into each instantiation.
  auto &own_scope = *sm.Tree().TempScopes.emplace_back(MakeUnique<scopes::Scope>(
    scopes::ScopeBlockName::FromParts("default", {}, written.PosStart()),
    const_cast<scopes::Scope&>(declared_in), FromPtr(declared_in.AstNode)));
  own_scope.IsDefaultValue = true;
  auto tm = sm.NewManagerAt(own_scope);

  const auto read = bindings.has_value()
    ? expr_parts::ReadExpr(written, ExprSubst::In(declared_in, *bindings))
    : nullptr;
  auto const &source = read != nullptr ? *read : written;
  auto value = asts::AstDuplicate(source);
  value->Analyse(tm, meta);
  if (own_scope.Children.empty() and own_scope.LetBindings.empty()) { return value; }

  value = CallOfClosure(asts::AstDuplicate(source), asts::AstCloneShared(meta.AssignmentTargetType));
  value->Analyse(tm, meta);
  return value;
}

auto spp::analyse::utils::default_values::RequireNotInDefault(
  asts::Ast const &leaves, scopes::ScopeManager const &sm, asts::meta::CompilerMetaData const &meta) -> void {
  using namespace spp::analyse::errors;
  RaiseIf<SppInvalidDefaultValueError>(meta.DefaultValueScope != nullptr, ERR_ARGS(leaves));
}

SPP_MOD_BEGIN
spp::analyse::utils::default_values::DeclaredDefault::DeclaredDefault() = default;
spp::analyse::utils::default_values::DeclaredDefault::~DeclaredDefault() = default;

auto spp::analyse::utils::default_values::DeclaredDefault::Analyse(
  asts::ExpressionAst const &written, asts::utils::DeclaredType const &type,
  scopes::ScopeManager &sm, asts::meta::CompilerMetaData &meta) -> void {
  using namespace spp::analyse::errors;
  _Facts = MakeUnique<body_facts::BodyFacts>();
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());
  _Value = AnalyseDefault(written, type.Get(), *sm.CurrentScope, sm, meta);

  // The default's type is only spelled out for the error.
  if (not type_compare::Assignable(
    type.In(*sm.CurrentScope), _Value->InferTypeRef(sm, meta), *sm.CurrentScope, *sm.CurrentScope)) {
    const auto default_type = _Value->InferType(sm, meta);
    Raise<SppTypeMismatchError>(ERR_ARGS(*type.Written, *type.Get(), written, *default_type));
  }
}

auto spp::analyse::utils::default_values::DeclaredDefault::CheckMemory(
  scopes::ScopeManager &sm, asts::meta::CompilerMetaData &meta) const -> void {
  // Its "GenOnce" frames are made by each call taking a copy of it ("CompilerMetaData::DefaultValueScope").
  if (_Value == nullptr) { return; }
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());
  const auto _meta_guard = asts::meta::MetaGuard(meta);
  meta.DefaultValueScope = sm.CurrentScope;
  _Value->CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(*_Value, *_Value, sm, meta);
}

SPP_MOD_END
