module;
#include <spp/macros.hpp>

module spp.analyse.utils.expr_parts;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.packs;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.assignment_statement_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.binary_expression_ast;
import spp.asts.case_expression_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_destructure_ast;
import spp.asts.case_pattern_variant_destructure_attribute_binding_ast;
import spp.asts.case_pattern_variant_destructure_object_ast;
import spp.asts.case_pattern_variant_destructure_skip_multiple_arguments_ast;
import spp.asts.case_pattern_variant_else_case_ast;
import spp.asts.case_pattern_variant_expression_ast;
import spp.asts.case_pattern_variant_literal_ast;
import spp.asts.case_pattern_variant_single_identifier_ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.elements_literal_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_optional_ast;
import spp.asts.gen_expression_ast;
import spp.asts.gen_with_expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.is_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.let_statement_uninitialized_ast;
import spp.asts.literal_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.asts.local_variable_destructure_attribute_binding_ast;
import spp.asts.local_variable_destructure_object_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.logical_expression_ast;
import spp.asts.loop_conditional_expression_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.asts.loop_else_statement_ast;
import spp.asts.loop_expression_ast;
import spp.asts.loop_iterable_expression_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_argument_shorthand_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_index_ast;
import spp.asts.postfix_expression_operator_keyword_res_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_slice_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.ret_statement_ast;
import spp.asts.spread_expression_ast;
import spp.asts.statement_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.unary_expression_ast;
import spp.asts.unary_expression_operator_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.comp_value;
import spp.asts.utils.declared_type;
import spp.lex.tokens;
import spp.utils.interner;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, TypeAst);

namespace {
  using ReplaceExpr = spp::FuncRef<void(spp::Unique<spp::asts::ExpressionAst>)>;
  using ReplaceType = spp::FuncRef<void(spp::Shared<spp::asts::TypeAst>)>;

  /// Goes through an expression's parts in the order they run. What is done at
  /// each is the walk's own: "OnExpr" for a value, which goes on into it with
  /// "Parts", and "OnType" for a type. Either answers true to stop. "OnMark" is
  /// told what else sets a node apart: its kind, a "mut", an operator, a name it
  /// declares, how many parts it has, or that one is missing.
  struct PartWalk {
    virtual ~PartWalk() = default;
    virtual auto OnExpr(spp::asts::ExpressionAst &part, ReplaceExpr replace) -> bool = 0;
    virtual auto OnType(spp::asts::TypeAst const &type, ReplaceType replace) -> bool = 0;
    virtual auto OnMark(CompKey::Mark, std::uint64_t) -> void {}

    /// Each part directly in "node", which has none of its own if it is a
    /// literal, a name or a token.
    auto Parts(spp::asts::Ast &node) -> bool;

  protected:
    /// A value held in "slot", if there is one.
    template <typename T>
    auto Expr(T &slot) -> bool;

    /// "on_each" for each of "parts", after how many there are.
    auto Each(auto &parts, auto const &on_each) -> bool;

    /// The arguments of a call or an object, or a closure's captures.
    auto Args(auto &args) -> bool;

    /// "OnMark" for each of a node's own details. Never stops.
    auto Marks(auto const &... details) -> bool;

    /// A type held in "slot", as it resolved if it is a "DeclaredType".
    auto Type(spp::Shared<spp::asts::TypeAst> &slot) -> bool;
    auto Type(spp::asts::utils::DeclaredType &slot) -> bool;

    /// A type wherever it is held. One naming what the expression declares
    /// itself ("P[X, k]" after "type X = A") means nothing outside, so it is
    /// asked about in pieces: what it is made from, then each argument.
    auto Type(spp::asts::TypeAst const &type, ReplaceType replace) -> bool;

    /// A generic argument of either kind.
    auto GnArg(spp::asts::GenericArgumentAst &arg) -> bool;

    /// The parts of what is no value itself (a pattern, a branch).
    template <typename T>
    auto Inside(spp::Unique<T> const &node) -> bool;

  private:
    /// The names the expression declares itself, in effect where the walk is.
    spp::Vec<spp::utils::InternedId> _Own;

    auto _Mark(auto const &detail) -> void;

    auto _Postfix(spp::asts::PostfixExpressionAst &postfix) -> bool;
    auto _Case(spp::asts::CaseExpressionAst &case_expr) -> bool;
    auto _Loop(spp::asts::LoopExpressionAst &loop, spp::FuncRef<bool()> head) -> bool;
    auto _TypeStatement(spp::asts::TypeStatementAst &statement) -> bool;

    /// Whether "type" names anything in "_Own", at any depth.
    SPP_ATTR_NODISCARD auto _NamesOwn(spp::asts::TypeAst const &type) const -> bool;

    /// "walk", with what it declares gone after it.
    auto _Within(spp::FuncRef<bool()> walk) -> bool;
  };

  /// "AnyCompPart".
  struct FindWalk final : PartWalk {
    spp::Func<bool(spp::asts::IdentifierAst const &)> const &Name;
    spp::Func<bool(spp::asts::TypeAst const &)> const &Owner;
    spp::Func<bool(spp::asts::ExpressionAst const &)> const &Value;

    FindWalk(decltype(Name) name, decltype(Owner) owner, decltype(Value) value) :
      Name(name), Owner(owner), Value(value) {}

    auto OnExpr(spp::asts::ExpressionAst &part, ReplaceExpr replace) -> bool override;
    auto OnType(spp::asts::TypeAst const &type, ReplaceType replace) -> bool override;
  };

  /// "ReadExpr", in a copy.
  struct ReadWalk final : PartWalk {
    spp::analyse::scopes::ExprSubst const &Sub;

    explicit ReadWalk(decltype(Sub) sub) : Sub(sub) {}

    auto OnExpr(spp::asts::ExpressionAst &part, ReplaceExpr replace) -> bool override;
    auto OnType(spp::asts::TypeAst const &type, ReplaceType replace) -> bool override;

  private:
    /// A comp pack, spread or named alone in a tuple, is its elements there.
    auto _ReadTupleElems(spp::asts::TupleLiteralAst &tuple) -> void;
  };

  /// "OpaqueKeyOf".
  struct KeyWalk final : PartWalk {
    Scope const &In;
    CompKey Key = CompKey::OfOpaque();

    explicit KeyWalk(Scope const &in) : In(in) {}

    auto OnExpr(spp::asts::ExpressionAst &part, ReplaceExpr replace) -> bool override;
    auto OnType(spp::asts::TypeAst const &type, ReplaceType replace) -> bool override;
    auto OnMark(CompKey::Mark mark, std::uint64_t detail) -> void override;
  };
}

auto PartWalk::_Mark(auto const &detail) -> void {
  using Mark = CompKey::Mark;
  using T = std::remove_cvref_t<decltype(detail)>;
  const auto as_word = [](auto const x) { return static_cast<std::uint64_t>(x); };
  if constexpr (std::same_as<T, spp::Shared<spp::asts::IdentifierAst>>) {
    if (detail != nullptr) { return OnMark(Mark::Name, as_word(detail->NameId())); }
    OnMark(Mark::None, 0);
  }
  else if constexpr (std::same_as<T, spp::Unique<spp::asts::ConventionAst>>) {
    OnMark(Mark::Detail, detail != nullptr ? as_word(detail->Tag()) : 0);
  }
  else if constexpr (std::same_as<T, spp::utils::InternedId>) { OnMark(Mark::Name, as_word(detail)); }
  else if constexpr (std::same_as<T, spp::lex::Token>) { OnMark(Mark::Detail, as_word(detail.Kind())); }
  else { OnMark(Mark::Detail, as_word(detail)); }
}

auto PartWalk::Marks(auto const &... details) -> bool {
  (_Mark(details), ...);
  return false;
}

auto PartWalk::Each(auto &parts, auto const &on_each) -> bool {
  return Marks(parts.size()) or genex::any_of(parts, on_each);
}

auto PartWalk::Args(auto &args) -> bool {
  return Each(args, [this](auto &arg) {
    if constexpr (requires { arg->Conv; }) {
      auto const *const keyword = arg->template To<spp::asts::FunctionCallArgumentKeywordAst>();
      auto const *const positional = arg->template To<spp::asts::FunctionCallArgumentPositionalAst>();
      Marks(
        arg->Conv, keyword != nullptr ? keyword->Name : nullptr,
        positional != nullptr and positional->TokUnpack != nullptr);
    }
    else {
      auto const *const shorthand = arg->template To<spp::asts::ObjectInitializerArgumentShorthandAst>();
      Marks(arg->Name, shorthand != nullptr and shorthand->TokEllipsis != nullptr);
    }
    return Expr(arg->Val);
  });
}

template <typename T>
auto PartWalk::Expr(T &slot) -> bool {
  auto *const part = slot.get();
  if (part == nullptr) { return Marks(false); }
  if (part->Kind() == spp::asts::AstKind::kIdentifierAst) {
    const auto name = part->template As<spp::asts::IdentifierAst>()->NameId();
    if (genex::contains(_Own, name)) { return Marks(name); }
  }
  return OnExpr(
    *part->template As<spp::asts::ExpressionAst>(),
    [&slot](spp::Unique<spp::asts::ExpressionAst> with) { slot = std::move(with); });
}

auto PartWalk::Type(spp::Shared<spp::asts::TypeAst> &slot) -> bool {
  return slot == nullptr ? Marks(false) : Type(*slot, [&slot](spp::Shared<spp::asts::TypeAst> with) {
    slot = std::move(with);
  });
}

auto PartWalk::Type(spp::asts::utils::DeclaredType &slot) -> bool {
  return slot.Get() == nullptr ? Marks(false) : Type(*slot.Get(), [&slot](spp::Shared<spp::asts::TypeAst> with) {
    slot = spp::asts::utils::DeclaredType(std::move(with));
  });
}

auto PartWalk::Type(spp::asts::TypeAst const &type, const ReplaceType replace) -> bool {
  if (_Own.empty() or not _NamesOwn(type)) { return OnType(type, replace); }

  // What it is made from is only asked about: it is found
  // where the arguments are, so it stays as written.
  const auto bare = AstCloneShared(&type);
  for (auto const *part : bare->TypeParts()) { part->GnArgGroup->Args.clear(); }
  if (not _NamesOwn(*bare) and OnType(*bare, [](auto) {})) { return true; }
  auto const *const conv = type.GetConvention();
  Marks(conv != nullptr ? conv->Tag() : spp::asts::ConventionTag::MOV);
  const auto parts = type.TypeParts();
  return Each(parts, [this](auto const *part) {
    return Marks(part->NameId()) or Each(part->GnArgGroup->Args, [this](auto const &arg) { return GnArg(*arg); });
  });
}

auto PartWalk::GnArg(spp::asts::GenericArgumentAst &arg) -> bool {
  Marks(arg.KeywordName() != nullptr ? arg.KeywordName()->LastTypePart()->NameId() : spp::utils::InternedId::Empty);
  if (arg.IsTypeArg()) { return Type(arg.TypeVal); }
  return OnExpr(*arg.CompVal.Get(), [&arg](spp::Unique<spp::asts::ExpressionAst> with) {
    arg.CompVal = spp::asts::utils::CompValue(std::move(with));
  });
}

auto PartWalk::_NamesOwn(spp::asts::TypeAst const &type) const -> bool {
  const auto own = [this](auto const &name) { return genex::contains(_Own, name.NameId()); };
  return spp::analyse::utils::type_predicates::AnyTypePart(type, own, own);
}

template <typename T>
auto PartWalk::Inside(spp::Unique<T> const &node) -> bool {
  return node != nullptr ? Parts(*node) : Marks(false);
}

auto PartWalk::_Within(const spp::FuncRef<bool()> walk) -> bool {
  const auto outside = _Own.size();
  const auto stop = walk();
  _Own.resize(outside);
  return stop;
}

auto PartWalk::_Postfix(spp::asts::PostfixExpressionAst &postfix) -> bool {
  using namespace spp::asts;
  // A type is read as it resolved, and stays as it was written.
  if (auto const *const type = postfix.Operand().To<TypeAst>(); type != nullptr) {
    if (Type(*type, [&postfix](spp::Shared<TypeAst> with) { postfix.ResolveLhsAs(std::move(with)); })) {
      return true;
    }
  }

  // The name on the left of a "::" is a namespace, not a value.
  else if (not IsStaticMemberAccess(postfix) or postfix.Lhs->Kind() != AstKind::kIdentifierAst) {
    if (Expr(postfix.Lhs)) { return true; }
  }
  return Parts(*postfix.Op);
}

auto PartWalk::_Case(spp::asts::CaseExpressionAst &case_expr) -> bool {
  // What the condition binds ("case x is Some(n) { .. }") is for the first
  // branch only.
  const auto in_branch = [this](auto const &branch) { return _Within([&] { return Parts(*branch); }); };
  auto &branches = case_expr.Branches;
  Marks(branches.size());
  return _Within([&] {
    return Expr(case_expr.Cond) or (not branches.empty() and in_branch(branches.front()));
  }) or genex::any_of(branches | genex::views::drop(1), in_branch);
}

auto PartWalk::_Loop(spp::asts::LoopExpressionAst &loop, const spp::FuncRef<bool()> head) -> bool {
  // What the head binds is for the body, not for the "else".
  return _Within([&] { return head() or Inside(loop.Body); })
    or (loop.ElseBlock != nullptr ? Inside(loop.ElseBlock->Body) : Marks(false));
}

auto PartWalk::_TypeStatement(spp::asts::TypeStatementAst &statement) -> bool {
  // Its parameters are for what it stands for, its name for
  // the statements after. A block cannot redeclare a type
  // seen from it (E14), so neither hides an outer one.
  auto &params = statement.GnParamGroup->Params;
  const auto in_target = [&] {
    for (auto const &param : params) { _Own.emplace_back(param->Name->LastTypePart()->NameId()); }
    return Each(params, [this](auto &param) {
      // A copy of the statement shares what stays as written.
      const auto written = [this](spp::Shared<spp::asts::ExpressionAst> const &value) {
        auto copy = value != nullptr ? AstDuplicate(*value) : nullptr;
        return Expr(copy);
      };
      auto constraints = param->TypeConstraints != nullptr
        ? param->TypeConstraints->Constraints
        : spp::Vec<spp::Shared<spp::asts::TypeAst>>();
      return Marks(param->Name->LastTypePart()->NameId(), param->IsVariadic())
        or Each(constraints, [this](auto &constraint) { return Type(constraint); })
        or Type(param->CompType) or written(param->CompConstraint)
        or Type(param->TypeDefault) or written(param->CompDefault);
    }) or Type(statement.OldType);
  };
  if (_Within(in_target)) { return true; }
  _Own.emplace_back(statement.NewType->NameId());
  return Marks(statement.NewType->NameId());
}

auto PartWalk::Parts(spp::asts::Ast &node) -> bool {
  using namespace spp::asts;
  const auto inside = [this](auto const &part) { return Inside(part); };
  const auto declare = [this](IdentifierAst const &name) {
    _Own.emplace_back(name.NameId());
    return Marks(name.NameId());
  };
  const auto expr = [this](auto &slot) { return Expr(slot); };

  Marks(node.Kind());
  switch (node.Kind()) {
    // Operations.
    case AstKind::kParenthesisedExpressionAst: { return Expr(node.As<ParenthesisedExpressionAst>()->Expr); }
    case AstKind::kSpreadExpressionAst: { return Expr(node.As<SpreadExpressionAst>()->Expr); }
    case AstKind::kUnaryExpressionAst: {
      auto &unary = *node.As<UnaryExpressionAst>();
      return Marks(unary.Op->Kind()) or Expr(unary.Expr);
    }
    case AstKind::kGenExpressionAst: {
      auto &gen = *node.As<GenExpressionAst>();
      return Marks(gen.Conv) or Expr(gen.Expr);
    }
    case AstKind::kGenWithExpressionAst: { return Expr(node.As<GenWithExpressionAst>()->Expr); }
    case AstKind::kPostfixExpressionAst: { return _Postfix(*node.As<PostfixExpressionAst>()); }
    case AstKind::kBinaryExpressionAst: {
      auto &binary = *node.As<BinaryExpressionAst>();
      return Marks(binary.TokOp) or Expr(binary.Lhs) or Expr(binary.Rhs);
    }
    case AstKind::kLogicalExpressionAst: {
      auto &logical = *node.As<LogicalExpressionAst>();
      return Marks(logical.TokOp) or Expr(logical.Lhs) or Expr(logical.Rhs);
    }
    case AstKind::kIsExpressionAst: {
      auto &is_expr = *node.As<IsExpressionAst>();
      return Expr(is_expr.Lhs) or Inside(is_expr.Rhs);
    }

    // What a postfix operator is given.
    case AstKind::kPostfixExpressionOperatorIndexAst: {
      auto &index = *node.As<PostfixExpressionOperatorIndexAst>();
      return Marks(index.TokMut) or Expr(index.Expr);
    }
    case AstKind::kPostfixExpressionOperatorSliceAst: {
      auto &slice = *node.As<PostfixExpressionOperatorSliceAst>();
      return Marks(slice.TokMut) or Expr(slice.ExprLBound) or Expr(slice.ExprRBound);
    }
    case AstKind::kPostfixExpressionOperatorKeywordResAst: {
      return Args(node.As<PostfixExpressionOperatorKeywordResAst>()->FnArgGroup->Args);
    }
    case AstKind::kPostfixExpressionOperatorFunctionCallAst: {
      auto &call = *node.As<PostfixExpressionOperatorFunctionCallAst>();
      const auto generic = [this](auto &arg) { return GnArg(*arg); };
      return Marks(call.Fold != nullptr) or Each(call.GnArgGroup->Args, generic) or Args(call.FnArgGroup->Args);
    }
    case AstKind::kPostfixExpressionOperatorRuntimeMemberAccessAst: {
      return Marks(node.As<PostfixExpressionOperatorRuntimeMemberAccessAst>()->Name);
    }
    case AstKind::kPostfixExpressionOperatorStaticMemberAccessAst: {
      return Marks(node.As<PostfixExpressionOperatorStaticMemberAccessAst>()->Name);
    }

    // Literals.
    case AstKind::kTupleLiteralAst: { return Each(node.As<TupleLiteralAst>()->Elems, expr); }
    case AstKind::kArrayLiteralExplicitElementsAst: {
      return Each(node.As<ArrayLiteralExplicitElementsAst>()->Elems, expr);
    }
    case AstKind::kArrayLiteralRepeatedElementAst: {
      auto &array = *node.As<ArrayLiteralRepeatedElementAst>();
      return Expr(array.Elem) or OnExpr(*array.Size.Get(), [&array](spp::Unique<ExpressionAst> with) {
        array.Size = spp::asts::utils::CompValue(std::move(with));
      });
    }
    case AstKind::kObjectInitializerAst: {
      auto &object = *node.As<ObjectInitializerAst>();
      return Type(object.Type) or Args(object.ArgGroup->Args);
    }

    // Blocks.
    case AstKind::kInnerScopeExpressionAst: {
      // Only a statement that declares a name leaves it to the ones after.
      return _Within([&] {
        return Each(node.As<InnerScopeExpressionAst>()->Members, [this](auto &member) {
          if (member->template To<ExpressionAst>() == nullptr) { return Parts(*member); }
          return _Within([&] { return Expr(member); });
        });
      });
    }
    case AstKind::kCaseExpressionAst: { return _Case(*node.As<CaseExpressionAst>()); }
    case AstKind::kCaseExpressionBranchAst: {
      auto &branch = *node.As<CaseExpressionBranchAst>();
      return Marks(branch.Op) or Each(branch.Patterns, inside) or Inside(branch.Guard) or Inside(branch.Body);
    }
    case AstKind::kPatternGuardAst: { return Expr(node.As<PatternGuardAst>()->Expr); }
    case AstKind::kLoopConditionalExpressionAst: {
      auto &loop = *node.As<LoopConditionalExpressionAst>();
      return _Loop(loop, [&] { return Expr(loop.Cond); });
    }
    case AstKind::kLoopIterableExpressionAst: {
      auto &loop = *node.As<LoopIterableExpressionAst>();
      return _Loop(loop, [&] { return Expr(loop.Iterable) or Inside(loop.Var); });
    }
    case AstKind::kClosureExpressionAst: {
      auto &closure = *node.As<ClosureExpressionAst>();
      auto &params = closure.PcGroup->ParamGroup->Params;
      if (Marks(closure.Tok) or Args(closure.PcGroup->CaptureGroup->Captures)) { return true; }
      return _Within([&] {
        return Each(params, [this](auto &param) {
          auto *const optional = param->template To<FunctionParameterOptionalAst>();
          return Marks(param->Kind()) or (optional != nullptr and Expr(optional->DefaultVal))
            or Type(param->Type) or Inside(param->Var);
        })
          or Type(closure.ReturnType) or Expr(closure.Body);
      });
    }

    // Statements. A "let" declares its name after its value.
    case AstKind::kLetStatementInitializedAst: {
      auto &let = *node.As<LetStatementInitializedAst>();
      return _Within([&] { return Expr(let.Val); }) or Type(let.Type) or Inside(let.Var);
    }
    case AstKind::kLetStatementUninitializedAst: {
      auto &let = *node.As<LetStatementUninitializedAst>();
      return Type(let.Type) or Inside(let.Var);
    }
    case AstKind::kCmpStatementAst: {
      auto &constant = *node.As<CmpStatementAst>();
      return Type(constant.Type) or OnExpr(*constant.Value.Get(), [&constant](spp::Unique<ExpressionAst> with) {
        constant.Value = spp::asts::utils::CompValue(std::move(with));
      }) or declare(*constant.Name);
    }
    case AstKind::kTypeStatementAst: { return _TypeStatement(*node.As<TypeStatementAst>()); }
    case AstKind::kAssignmentStatementAst: {
      auto &assignment = *node.As<AssignmentStatementAst>();
      return Each(assignment.Lhs, expr) or Each(assignment.Rhs, expr);
    }
    case AstKind::kRetStatementAst: { return Expr(node.As<RetStatementAst>()->Expr); }
    case AstKind::kLoopControlFlowStatementAst: {
      auto &flow = *node.As<LoopControlFlowStatementAst>();
      return Marks(flow.Exits.Count, flow.TokSkip) or Expr(flow.Expr);
    }

    // Patterns.
    case AstKind::kLocalVariableSingleIdentifierAst: {
      auto const &var = *node.As<LocalVariableSingleIdentifierAst>();
      return Marks(var.Conv, var.TokMut, var.Name) or declare(var.Alias != nullptr ? *var.Alias->Name : *var.Name);
    }
    case AstKind::kLocalVariableDestructureAttributeBindingAst: {
      auto const &binding = *node.As<LocalVariableDestructureAttributeBindingAst>();
      return Marks(binding.Name) or Inside(binding.Val);
    }
    case AstKind::kLocalVariableDestructureSkipMultipleArgumentsAst: {
      return Inside(node.As<LocalVariableDestructureSkipMultipleArgumentsAst>()->Binding);
    }
    case AstKind::kLocalVariableDestructureObjectAst: {
      auto &object = *node.As<LocalVariableDestructureObjectAst>();
      return Type(object.Type) or Each(object.Elems, inside);
    }
    case AstKind::kLocalVariableDestructureArrayAst:
    case AstKind::kLocalVariableDestructureTupleAst: {
      return Each(node.As<LocalVariableDestructureAst>()->Elems, inside);
    }
    case AstKind::kCasePatternVariantSingleIdentifierAst: {
      auto const &var = *node.As<CasePatternVariantSingleIdentifierAst>();
      return Marks(var.Conv, var.TokMut, var.Name) or declare(var.Alias != nullptr ? *var.Alias->Name : *var.Name);
    }
    case AstKind::kCasePatternVariantDestructureAttributeBindingAst: {
      auto const &binding = *node.As<CasePatternVariantDestructureAttributeBindingAst>();
      return Marks(binding.Name) or Inside(binding.Val);
    }
    case AstKind::kCasePatternVariantDestructureSkipMultipleArgumentsAst: {
      return Inside(node.As<CasePatternVariantDestructureSkipMultipleArgumentsAst>()->Binding);
    }
    case AstKind::kCasePatternVariantDestructureObjectAst: {
      auto &object = *node.As<CasePatternVariantDestructureObjectAst>();
      return Type(object.Type) or Each(object.Elems, inside);
    }
    case AstKind::kCasePatternVariantDestructureArrayAst:
    case AstKind::kCasePatternVariantDestructureTupleAst: {
      return Each(node.As<CasePatternVariantDestructureAst>()->Elems, inside);
    }
    case AstKind::kCasePatternVariantExpressionAst: {
      return Expr(node.As<CasePatternVariantExpressionAst>()->Expr);
    }
    case AstKind::kCasePatternVariantLiteralAst: {
      return OnExpr(*node.As<CasePatternVariantLiteralAst>()->Literal, [](auto) {});
    }
    case AstKind::kCasePatternVariantElseCaseAst: {
      return Inside(node.As<CasePatternVariantElseCaseAst>()->CaseExpr);
    }
    // No parts. A kind with some that is missed here gives two values one key.
    default: { return false; }
  }
}

auto FindWalk::OnExpr(spp::asts::ExpressionAst &part, const ReplaceExpr replace) -> bool {
  // One held by reference is what it refers to.
  if (part.Kind() == spp::asts::AstKind::kOperandRefAst) {
    return OnExpr(*part.Referred()->As<spp::asts::ExpressionAst>(), replace);
  }
  if (Value != nullptr and Value(part)) { return true; }
  if (auto const *const name = part.To<spp::asts::IdentifierAst>(); name != nullptr) {
    return Name != nullptr and Name(*name);
  }
  return Parts(part);
}

auto FindWalk::OnType(spp::asts::TypeAst const &type, ReplaceType) -> bool {
  return Owner != nullptr and Owner(type);
}

auto ReadWalk::OnExpr(spp::asts::ExpressionAst &part, const ReplaceExpr replace) -> bool {
  using namespace spp::asts;
  const auto kind = part.Kind();
  if (kind == AstKind::kIdentifierAst or kind == AstKind::kOperandRefAst or part.To<TypeAst>() != nullptr) {
    replace(AstClone(spp::analyse::utils::expr_parts::ReadExpr(part, Sub)));
    return false;
  }
  if (kind == AstKind::kTupleLiteralAst) { _ReadTupleElems(*part.As<TupleLiteralAst>()); }
  else { Parts(part); }

  // The author wrote "T()", not what "T" is here (the zero-type check).
  if (kind == AstKind::kObjectInitializerAst) { part.As<ObjectInitializerAst>()->IsWritten = false; }

  // The type analysis settled on is in the same terms as the elements.
  if (auto *const literal = part.To<ElementsLiteralAst>(); literal != nullptr and literal->SettledType() != nullptr) {
    literal->SettleType(spp::analyse::utils::type_resolution::ReadType(*literal->SettledType(), Sub));
  }
  return false;
}

auto ReadWalk::OnType(spp::asts::TypeAst const &type, const ReplaceType replace) -> bool {
  replace(spp::analyse::utils::type_resolution::ReadType(type, Sub));
  return false;
}

auto ReadWalk::_ReadTupleElems(spp::asts::TupleLiteralAst &tuple) -> void {
  using namespace spp::asts;
  auto elems = spp::Vec<spp::Unique<ExpressionAst>>();
  elems.reserve(tuple.Elems.size());
  for (auto &elem : tuple.Elems) {
    auto const *const name = elem->To<IdentifierAst>();
    auto const *const sym = name != nullptr ? Sub.Written->FindVarSymbol(*name) : nullptr;
    const auto is_pack = sym != nullptr and sym->IsVariadic;
    Expr(elem);

    auto const *const spread = elem->To<SpreadExpressionAst>();
    auto const *const spread_tuple = spread != nullptr ? spread->Expr->To<TupleLiteralAst>() : nullptr;
    if (spread_tuple != nullptr) {
      for (auto const &inner : spread_tuple->Elems) { elems.emplace_back(AstClone(inner)); }
    }
    else if (is_pack and elem->To<TupleLiteralAst>() != nullptr) {
      for (auto const *inner : spp::analyse::utils::packs::CompPackElements(*elem)) {
        elems.emplace_back(AstClone(inner));
      }
    }
    else { elems.emplace_back(std::move(elem)); }
  }
  tuple.Elems = std::move(elems);
}

auto KeyWalk::OnMark(const CompKey::Mark mark, const std::uint64_t detail) -> void {
  Key.Words.push_back(CompKey::WordOf(mark, detail));
}

auto KeyWalk::OnExpr(spp::asts::ExpressionAst &part, const ReplaceExpr replace) -> bool {
  using namespace spp::asts;
  using Mark = CompKey::Mark;
  if (part.Kind() == AstKind::kOperandRefAst) { return OnExpr(*part.Referred()->As<ExpressionAst>(), replace); }
  if (part.Kind() == AstKind::kParenthesisedExpressionAst) {
    return OnExpr(*part.As<ParenthesisedExpressionAst>()->Expr, replace);
  }
  if (auto const *const type = part.To<TypeAst>(); type != nullptr) { return OnType(*type, [](auto) {}); }

  // A name is what it means, however it is written: "far" after
  // "use m::far", or "m::far".
  auto const *const access = part.To<PostfixExpressionAst>();
  const auto is_name = part.Kind() == AstKind::kIdentifierAst
    or (IsStaticMemberAccess(part) and access->Operand().To<TypeAst>() == nullptr);
  auto const *const sym = is_name ? In.FindVarSymbolOutermost(part).first : nullptr;
  if (is_name and sym == nullptr) {
    OnMark(Mark::Unresolved, static_cast<std::uint64_t>(spp::utils::Intern(part.ToString())));
  }
  else if (is_name and not sym->IsGn()) {
    const auto name = sym->UseTarget()->FqName()->ToString();
    OnMark(Mark::Symbol, static_cast<std::uint64_t>(spp::utils::Intern(name)));
  }

  // A parameter or a literal is a value with a key of its own.
  else if (is_name or (part.To<LiteralAst>() != nullptr and part.To<ElementsLiteralAst>() == nullptr)) {
    OnMark(Mark::Kid, 0);
    Key.Kids.push_back(In.CompIdOf(part));
  }
  else { Parts(part); }
  return false;
}

auto KeyWalk::OnType(spp::asts::TypeAst const &type, ReplaceType) -> bool {
  const auto id = In.TypeIdOf(type);
  if (id == nullptr) {
    OnMark(CompKey::Mark::Unresolved, static_cast<std::uint64_t>(spp::utils::Intern(type.ToString())));
    return false;
  }
  OnMark(CompKey::Mark::Type, 0);
  Key.Types.push_back(spp::analyse::scopes::TypeIdWord(id));
  return false;
}

auto spp::analyse::utils::expr_parts::OpaqueKeyOf(
  ExpressionAst const &expr, Scope const &scope) -> CompKey {
  auto walk = KeyWalk(scope);
  walk.OnExpr(const_cast<ExpressionAst&>(expr), [](auto) {});
  return std::move(walk.Key);
}

auto spp::analyse::utils::expr_parts::AnyCompPart(
  ExpressionAst const &expr, Func<bool(IdentifierAst const &)> const &comp_match,
  Func<bool(TypeAst const &)> const &owner, Func<bool(ExpressionAst const &)> const &value) -> bool {
  // The walk is the one that rewrites, but nothing here replaces a part.
  auto walk = FindWalk(comp_match, owner, value);
  return walk.OnExpr(const_cast<ExpressionAst&>(expr), [](auto) {});
}

auto spp::analyse::utils::expr_parts::ReadExpr(
  ExpressionAst const &written, ExprSubst const &sub) -> Shared<ExpressionAst> {
  // A name or a type is read by its identity.
  if (written.Kind() == asts::AstKind::kOperandRefAst) {
    return ReadExpr(*written.Referred()->As<ExpressionAst>(), sub);
  }
  if (written.Kind() == asts::AstKind::kIdentifierAst) { return type_resolution::ReadComp(written, sub); }
  if (auto const *const type = written.To<asts::TypeAst>(); type != nullptr) {
    return type_resolution::ReadType(*type, sub);
  }

  auto copy = Shared<ExpressionAst>(asts::AstDuplicate(written));
  ReadWalk(sub).OnExpr(*copy, [](auto) {});
  return copy;
}
