module spp.asts.utils.ast_utils;
import spp.asts.annotation_ast;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_member_ast;
import spp.asts.class_prototype_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.module_implementation_ast;
import spp.asts.module_prototype_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_deref_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_keyword_not_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.sup_implementation_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_statement_ast;
import spp.asts.use_statement_ast;
import spp.asts.use_statement_variable_ast;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.uid;
import genex;

auto spp::asts::AstNameOrNull(Ast &ast) -> Shared<TypeAst> {
  if (const auto cls = ast.To<ClassPrototypeAst>(); cls != nullptr) { return cls->Name; }
  if (const auto sup = ast.To<SupPrototypeFunctionsAst>(); sup != nullptr) { return sup->Name; }
  if (const auto ext = ast.To<SupPrototypeExtensionAst>(); ext != nullptr) { return ext->Name; }
  return nullptr;
}

auto spp::asts::AstName(Ast &ast) -> Shared<TypeAst> {
  if (auto name = AstNameOrNull(ast); name != nullptr) { return name; }
  Ice(ast, "AstName: this kind of ast has no name");
}

auto spp::asts::AstMembers(
  Ast &ast)
  -> Vec<Unique<Ast>>& {
  if (const auto mod = ast.To<ModulePrototypeAst>(); mod != nullptr) { return mod->Impl->Members; }
  if (const auto sup = ast.To<SupPrototypeFunctionsAst>(); sup != nullptr) { return sup->Impl->Members; }
  if (const auto ext = ast.To<SupPrototypeExtensionAst>(); ext != nullptr) { return ext->Impl->Members; }
  Ice(ast, "AstMembers: not a module or sup body");
}

auto spp::asts::AstAnnotations(
  Ast &ast) -> Vec<Unique<AnnotationAst>>* {
  if (const auto fun = ast.To<FunctionPrototypeAst>(); fun != nullptr) { return &fun->Annotations; }
  if (const auto cls = ast.To<ClassPrototypeAst>(); cls != nullptr) { return &cls->Annotations; }
  if (const auto attr = ast.To<ClassAttributeAst>(); attr != nullptr) { return &attr->Annotations; }
  if (const auto type = ast.To<TypeStatementAst>(); type != nullptr) { return &type->Annotations; }
  if (const auto cmp = ast.To<CmpStatementAst>(); cmp != nullptr) { return &cmp->Annotations; }
  if (const auto use = ast.To<UseStatementAst>(); use != nullptr) { return &use->HeldAnnotations(); }
  if (const auto use = ast.To<UseStatementVariableAst>(); use != nullptr) { return &use->HeldAnnotations(); }
  if (const auto sup = ast.To<SupPrototypeFunctionsAst>(); sup != nullptr) { return &sup->Annotations; }
  if (const auto ext = ast.To<SupPrototypeExtensionAst>(); ext != nullptr) { return &ext->Annotations; }
  return nullptr;
}

auto spp::asts::AstBody(
  Opt<Ast&> ast)
  -> Vec<Ast*> {
  // Special case for the top level scope for generic types
  // (sup scopes are constraints).
  if (not ast.has_value()) { return {}; }

  if (const auto cls = ast->To<ClassPrototypeAst>(); cls != nullptr) {
    return cls->Impl->Members | genex::views::ptr | genex::views::cast_dynamic<Ast*> | genex::to<Vec>();
  }
  if (const auto sup = ast->To<SupPrototypeFunctionsAst>(); sup != nullptr) {
    return sup->Impl->Members | genex::views::ptr | genex::views::cast_dynamic<Ast*> | genex::to<Vec>();
  }
  if (const auto ext = ast->To<SupPrototypeExtensionAst>(); ext != nullptr) {
    return ext->Impl->Members | genex::views::ptr | genex::views::cast_dynamic<Ast*> | genex::to<Vec>();
  }
  if (const auto fun = ast->To<FunctionPrototypeAst>(); fun != nullptr) {
    return fun->Impl->Members | genex::views::ptr | genex::views::cast_dynamic<Ast*> | genex::to<Vec>();
  }
  if (const auto mod = ast->To<ModulePrototypeAst>(); mod != nullptr) {
    return mod->Impl->Members | genex::views::ptr | genex::views::cast_dynamic<Ast*> | genex::to<Vec>();
  }

  Ice(*ast, "AstBody: this kind of ast has no body");
}

/// [CHECKED]
auto spp::asts::IsRuntimeMemberAccess(Ast const &ast) -> bool {
  const auto postfix = ast.To<PostfixExpressionAst>();
  return postfix != nullptr
    and postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>() != nullptr;
}

/// [CHECKED]
auto spp::asts::IsStaticMemberAccess(Ast const &ast) -> bool {
  const auto postfix = ast.To<PostfixExpressionAst>();
  return postfix != nullptr
    and postfix->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>() != nullptr;
}

/// [CHECKED]
auto spp::asts::IsDeref(Ast const &ast) -> bool {
  const auto postfix = ast.To<PostfixExpressionAst>();
  return postfix != nullptr
    and postfix->Op->To<PostfixExpressionOperatorDerefAst>() != nullptr;
}

auto spp::asts::Unparenthesised(Ast const &outer) -> Ast const* {
  auto const *ast = &outer;
  while (const auto paren = ast->To<ParenthesisedExpressionAst>()) {
    ast = paren->Expr.get();
  }
  return ast;
}

/// [CHECKED]
auto spp::asts::IsFuncCall(Ast const &ast) -> bool {
  const auto postfix = ast.To<PostfixExpressionAst>();
  return postfix != nullptr
    and postfix->Op->To<PostfixExpressionOperatorFunctionCallAst>() != nullptr;
}

auto spp::asts::BindLocal(
  Unique<ExpressionAst> &slot, Vec<Unique<StatementAst>> &prelude,
  const std::size_t pos) -> Unique<IdentifierAst> {
  // Bind the expression to a fresh local, "let $uid = <expr>",
  // and read the local where the expression was.
  const auto uid = spp::utils::Uid();
  prelude.emplace_back(MakeLet(MakeShared<IdentifierAst>(pos, Str(uid)), std::move(slot)));
  slot = MakeUnique<IdentifierAst>(pos, Str(uid));
  return MakeUnique<IdentifierAst>(pos, Str(uid));
}

auto spp::asts::MakeLet(
  Shared<IdentifierAst> name, Unique<ExpressionAst> &&value, const bool is_mut)
  -> Unique<LetStatementInitializedAst> {
  auto mut = is_mut ? MakeUnique<TokenAst>(name->PosStart(), lex::SppTokenType::KW_MUT, "mut") : nullptr;
  auto var = MakeUnique<LocalVariableSingleIdentifierAst>(std::move(mut), std::move(name), nullptr);
  return MakeLet(std::move(var), std::move(value));
}

auto spp::asts::MakeLet(
  Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value)
  -> Unique<LetStatementInitializedAst> {
  return MakeUnique<LetStatementInitializedAst>(nullptr, std::move(var), nullptr, nullptr, std::move(value));
}
