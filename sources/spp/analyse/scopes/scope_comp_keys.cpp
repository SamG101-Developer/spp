module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.scope;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbol_table;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.expr_parts;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.binary_expression_ast;
import spp.asts.case_expression_ast;
import spp.asts.char_literal_ast;
import spp.asts.closure_expression_ast;
import spp.asts.elements_literal_ast;
import spp.asts.expression_ast;
import spp.asts.held_value_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.is_expression_ast;
import spp.asts.literal_ast;
import spp.asts.logical_expression_ast;
import spp.asts.loop_expression_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.object_initializer_argument_shorthand_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_keyword_not_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.string_literal_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.unary_expression_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.compiler.module_tree;
import spp.lex.tokens;
import spp.utils.error_formatter;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.numbers;
import spp.utils.per_compile;
import spp.utils.ptr;
import spp.utils.stats;
import spp.utils.strings;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, AstCloneShared);
use_alias(spp::asts, AstDuplicate);
use_alias(spp::asts, BinaryExpressionAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, HeldValueAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts, TypeAst);

namespace spp::analyse::scopes {
  using spp::Pair;
  using spp::Vec;
  using spp::analyse::scopes::Scope;
  using spp::analyse::scopes::TypeId;
  using spp::analyse::scopes::TypeSymbol;
  using spp::asts::IdentifierAst;
  using spp::asts::TypeAst;
  using spp::asts::TypeIdentifierAst;

  /// The value each opaque comp identity (an "Opaque" node, or a "Literal") stands for, recorded as it is keyed
  /// ("RawCompKey"): no identity names it, so this is the only way back to it ("Scope::CompAstOf"). Keys are
  /// interned for the process, and the values are clones owned here, their names recording what they mean where
  /// they were first keyed.
  struct OpaqueValue {
    spp::Shared<spp::asts::ExpressionAst> Expr;
    /// Where it is keyed again ("Scope::SubstituteOpaque"); null for a literal, which names nothing.
    spp::analyse::scopes::Scope const *Where;
  };

  static auto OpaqueValues() -> spp::Map<spp::analyse::scopes::CompId, OpaqueValue>&;

  /// The identity of each opaque value naming nothing open, by the node recorded for it, which is its own and which
  /// every clone of it ("Scope::CompAstOf") stands for. Such a value is the same one wherever it is read.
  static auto OpaqueNodes() -> spp::Map<spp::asts::NodeId, spp::analyse::scopes::CompId>&;

  /// The key of a value read back from its identity, without looking up what it names in "scope", which may not see it
  /// ("own(3)" of "main", carried into a block of "std::function"). One that could not be evaluated yet is keyed again
  /// where it is written. None for any other value.
  static auto ReadBackKey(ExpressionAst const &expr, Scope const &scope) -> Opt<CompKey>;

  /// What "Self" is where "scope" is, read there: the nearest "sup" block's
  /// type as written ("Box[T]", over the block's own parameters, which its
  /// instantiation binds), else the nearest class over its own parameters; and
  /// the scope that says so (where a "Self::n" written in the block is
  /// declared, before the block is attached). A method's own "sup $M ext
  /// FunXxx" block (pre-processing lowers each method into one) is passed over:
  /// its "Self" is the mock, not the method's owner.
  static auto SelfOwnerIn(
    spp::analyse::scopes::Scope const &scope)
    -> spp::Pair<spp::analyse::scopes::TypeId, spp::analyse::scopes::Scope const*>;

  /// A literal that is no number or bool, keyed as what it decodes to: "\x41" and "A" are one value, as '\x41' and 'A'
  /// are. One that is no value (a number its type cannot hold, 'ab') is kept as written, for its own check to report.
  static auto RecordedLiteral(spp::asts::LiteralAst const &lit) -> CompKey;

  /// How a value with no part of its own ("f(n)") is built, as an "Opaque" key: each node's kind and details, and what
  /// each name, type and value in it is where "In" is. So two written differently that mean the same are one, and two
  /// written alike that do not are two.
  struct KeyWalk final : utils::expr_parts::PartVisitor {
    Scope const &In;

    /// Whether a part is keyed by itself ("RawCompKey"), so "1 + 2" in "f(k, 1 + 2)" is "3", or only described.
    bool Splits;
    CompKey Key = CompKey::OfOpaque();

    KeyWalk(Scope const &in, const bool splits) : In(in), Splits(splits) {}

    /// "part" as how it is built, whatever it comes to.
    auto Describe(ExpressionAst &part) -> void;

    auto OnExpr(ExpressionAst &part, ReplaceExpr replace) -> bool override;
    auto OnCallee(ExpressionAst &part, ReplaceExpr replace) -> bool override;
    auto OnType(TypeAst const &type, ReplaceType replace) -> bool override;
    auto OnMark(CompKey::Mark mark, std::uint64_t detail) -> void override;

  private:
    /// What the part before is held as, if its value does not say ("comp_generics::HeldTypeIdOf").
    auto _MarkHeld(TypeId type) -> void;

    /// Whether the walk is in a block, a "case", a loop or a closure. What is there may never run, so must not be
    /// evaluated to be keyed.
    bool _MayNotRun = false;
  };

  /// Whether "expr" has an "is", which binds names for what comes after it ("k is Some(n) and n > 1"): the two have no
  /// key apart.
  static auto BindsNames(ExpressionAst const &expr) -> bool;

  /// A value with no part of its own ("f(n)"), keyed as how it is built ("KeyWalk"), with the value
  /// recorded under it: the only way back to it ("Scope::CompAstOf"). A call naming nothing open is its result.
  static auto RecordedOpaque(ExpressionAst const &expr, Scope const &scope) -> CompKey;

  /// An object ("Some(val=n)") as its type and attributes ("CompKey::OfObject"), and the zero of a number or "Bool"
  /// ("U32()") as that value. None before it can be analysed, or for one of a type still open ("T()").
  static auto ObjectCompKey(spp::asts::ObjectInitializerAst const &object, Scope const &scope) -> Opt<CompKey>;

  /// The "cmp" constant "expr" names, by name or through its namespace ("k", "ns::k"), followed through a "use" to
  /// its target; none for anything else.
  static auto ConstantNamedBy(ExpressionAst const &expr, Scope const &scope) -> VariableSymbol const*;

  /// A "cmp" constant named by "expr", keyed as its value where it is declared. One whose value names itself again
  /// ("cmp a = b", "cmp b = a") is opaque, left for the constant's own checks to report.
  static auto ConstantCompKey(ExpressionAst const &expr, VariableSymbol const &constant, Scope const &scope) -> CompKey;

  /// Whether "expr", keyed as "key", is a "Bool": a bool value,
  /// a comparison or "and"/"or" (which always make one), or a
  /// comp parameter declared "Bool".
  static auto IsBoolOperand(ExpressionAst const &expr, CompKey const &key, Scope const &scope) -> bool;

  /// A postfix expression's key, where what it reads has one: a "Bool"'s "not", a constant named through a type
  /// ("T::SIZE"), an element ("ws.0") or an attribute ("k.b"). None for a call, or while what it reads is not known.
  static auto PostfixCompKey(PostfixExpressionAst const &pf, Scope const &scope) -> Opt<CompKey>;

  /// An expression's identity, as a comp key: folded as it is
  /// built, as a type's key is normalised as it is built
  /// ("InstanceIdOfArgs"), so "1 + 2" keys as "3". This is used to key
  /// a comp generic.
  static auto RawCompKey(ExpressionAst const &expr, Scope const &scope) -> CompKey;
}

auto spp::analyse::scopes::OpaqueValues() -> spp::Map<spp::analyse::scopes::CompId, OpaqueValue>& {
  static auto values = spp::utils::PerCompile<spp::Map<spp::analyse::scopes::CompId, OpaqueValue>>();
  return *values;
}

auto spp::analyse::scopes::OpaqueNodes() -> spp::Map<spp::asts::NodeId, spp::analyse::scopes::CompId>& {
  static auto nodes = spp::utils::PerCompile<spp::Map<spp::asts::NodeId, spp::analyse::scopes::CompId>>();
  return *nodes;
}

auto spp::analyse::scopes::ReadBackKey(ExpressionAst const &expr, Scope const &scope) -> Opt<CompKey> {
  const auto hit = OpaqueNodes().find(expr.GetNodeId());
  if (hit == OpaqueNodes().end()) { return Nullopt; }
  const auto id = hit->second;
  if (IsReadableCompId(id)) { return *id; }
  auto const *const where = OpaqueValues().at(id).Where;
  return where != &scope ? Opt<CompKey>(RawCompKey(expr, *where)) : Nullopt;
}

auto spp::analyse::scopes::SelfOwnerIn(
  spp::analyse::scopes::Scope const &scope)
  -> spp::Pair<spp::analyse::scopes::TypeId, spp::analyse::scopes::Scope const*> {
  for (auto const *s = &scope; s != nullptr; s = s->Parent) {
    // A type's own scope: a class's, or a generic parameter's.
    if (s->LinkedTypeSymbol != nullptr) { return {s->TypeIdOf(*s->LinkedTypeSymbol->GnSelfName()), s}; }
    if (s->AstNode == nullptr) { continue; }
    if (const auto name = spp::asts::AstNameOrNull(*s->AstNode); name != nullptr and not name->
      IsCompilerGeneratedType()) {
      return {s->TypeIdOf(*name), s};
    }
  }
  return {nullptr, nullptr};
}

auto spp::analyse::scopes::RecordedLiteral(spp::asts::LiteralAst const &lit) -> CompKey {
  // Marked by how it opens, so no two kinds share a text: a string's bytes after '"', a char's code point after "'".
  auto text = lit.ToString();
  if (auto const *const str = lit.To<spp::asts::StringLiteralAst>(); str != nullptr) {
    text = (str->BytePrefix ? "b\"" : "\"") + str->CppVal();
  }
  else if (auto const *const chr = lit.To<spp::asts::CharLiteralAst>();
    chr != nullptr and spp::utils::strings::IsSingleCharLiteral(chr->Val.Text)) {
    text = (chr->BytePrefix ? "b'" : "'") + std::to_string(chr->CppVal());
  }
  auto key = CompKey::OfLiteral(std::move(text));
  const auto id = InternCompKey(CompKey(key));
  if (not OpaqueValues().contains(id)) { OpaqueValues().emplace(id, OpaqueValue{AstCloneShared(&lit), nullptr}); }
  return key;
}

auto spp::analyse::scopes::KeyWalk::Describe(ExpressionAst &part) -> void {
  using namespace spp::asts;
  using Mark = CompKey::Mark;
  if (part.Kind() == AstKind::kOperandRefAst) { return Describe(*part.Referred()->As<ExpressionAst>()); }
  if (auto *const paren = part.To<ParenthesisedExpressionAst>(); paren != nullptr) { return Describe(*paren->Expr); }
  if (auto const *const held = part.To<HeldValueAst>(); held != nullptr) {
    Describe(held->Bare());
    return _MarkHeld(In.TypeIdOf(*held->Type));
  }
  if (auto const *const type = part.To<TypeAst>(); type != nullptr) {
    OnType(*type, [](auto) {});
    return;
  }

  // A name is what it means, however it is written: "far" after "use m::far", or "m::far".
  auto const *const access = part.To<PostfixExpressionAst>();
  const auto is_name = part.Kind() == AstKind::kIdentifierAst
    or (IsStaticMemberAccess(part) and access->Operand().To<TypeAst>() == nullptr);
  auto const *const sym = is_name ? In.FindVarSymbolOutermost(part).first : nullptr;
  if (is_name and sym == nullptr) {
    OnMark(Mark::Unresolved, static_cast<std::uint64_t>(spp::utils::Intern(part.ToString())));
  }
  else if (is_name and not sym->IsGn()) {
    OnMark(Mark::Symbol, static_cast<std::uint64_t>(spp::utils::Intern(sym->UseTarget()->FqName()->ToString())));
  }

  // A parameter or a literal is a value wherever it is.
  else if (is_name or (part.To<LiteralAst>() != nullptr and part.To<ElementsLiteralAst>() == nullptr)) {
    OnMark(Mark::Kid, 0);
    Key.Kids.push_back(In.CompIdOf(part));
  }
  else {
    const auto _may_not_run = spp::utils::functions::ScopedAssign(
      _MayNotRun, _MayNotRun or part.To<InnerScopeExpressionAst>() != nullptr
      or part.To<CaseExpressionAst>() != nullptr or part.To<LoopExpressionAst>() != nullptr
      or part.To<ClosureExpressionAst>() != nullptr);
    Parts(part);
  }
}

auto spp::analyse::scopes::KeyWalk::OnExpr(ExpressionAst &part, ReplaceExpr) -> bool {
  // One using a name declared around it means nothing by itself.
  if (not Splits or _MayNotRun or not _Own.empty() or BindsNames(part)) { Describe(part); }
  else {
    const auto id = In.CompIdOf(part);
    OnMark(CompKey::Mark::Kid, 0);
    Key.Kids.push_back(id);
    _MarkHeld(utils::comp_generics::HeldTypeIdOf(part, id, In));
  }
  return false;
}

auto spp::analyse::scopes::KeyWalk::_MarkHeld(const TypeId type) -> void {
  if (type == nullptr) { return; }
  OnMark(CompKey::Mark::Type, 1);
  Key.Types.push_back(TypeIdWord(type));
}

auto spp::analyse::scopes::KeyWalk::OnCallee(ExpressionAst &part, ReplaceExpr) -> bool {
  Describe(part);
  return false;
}

auto spp::analyse::scopes::KeyWalk::OnType(TypeAst const &type, ReplaceType) -> bool {
  const auto id = In.TypeIdOf(type);
  if (id == nullptr) {
    OnMark(CompKey::Mark::Unresolved, static_cast<std::uint64_t>(spp::utils::Intern(type.ToString())));
    return false;
  }
  OnMark(CompKey::Mark::Type, 0);
  Key.Types.push_back(TypeIdWord(id));
  return false;
}

auto spp::analyse::scopes::KeyWalk::OnMark(const CompKey::Mark mark, const std::uint64_t detail) -> void {
  Key.Words.push_back(CompKey::WordOf(mark, detail));
}

auto spp::analyse::scopes::BindsNames(ExpressionAst const &expr) -> bool {
  return utils::expr_parts::AnyCompPart(expr, nullptr, nullptr, [](ExpressionAst const &part) {
    return part.To<spp::asts::IsExpressionAst>() != nullptr;
  });
}

auto spp::analyse::scopes::RecordedOpaque(ExpressionAst const &expr, Scope const &scope) -> CompKey {
  // In this scope's terms first: a parameter bound here is its value, so only those still open are left to name.
  // A name on its own is no parameter ("RawCompKey" keys those), and reading one keys it.
  const auto read = expr.To<spp::asts::IdentifierAst>() != nullptr
    ? AstCloneShared(&expr)
    : utils::expr_parts::ReadExpr(expr, ExprSubst::Across(scope, GenericSubst(), scope));
  utils::type_resolution::StampCompParts(*read, scope);

  const auto runs_code = utils::expr_parts::AnyCompPart(*read, nullptr, nullptr, [](ExpressionAst const &part) {
    return spp::asts::IsFuncCall(part) or part.To<spp::asts::UnaryExpressionAst>() != nullptr
      or part.To<spp::asts::IsExpressionAst>() != nullptr
      or part.To<spp::asts::InnerScopeExpressionAst>() != nullptr
      or part.To<spp::asts::CaseExpressionAst>() != nullptr or part.To<spp::asts::LoopExpressionAst>() != nullptr;
  });
  const auto reads_object = utils::expr_parts::AnyCompPart(*read, nullptr, nullptr, [](ExpressionAst const &part) {
    return part.To<spp::asts::ObjectInitializerAst>() != nullptr or IsRuntimeMemberAccess(part);
  });
  auto walk = KeyWalk(scope, true);
  walk.Describe(const_cast<ExpressionAst&>(*read));
  auto key = std::move(walk.Key);
  key.IsUnread = (runs_code and IsConcreteCompId(InternCompKey(CompKey(key))))
    or (reads_object and not utils::comp_generics::CanReadValues());
  const auto id = InternCompKey(CompKey(key));

  // A call or a block naming nothing open is what it evaluates to.
  if (runs_code and key.IsUnread) {
    if (const auto value = utils::comp_generics::EvaluateKeyed(id, *read, scope); value != nullptr) {
      return RawCompKey(*value, scope);
    }
  }
  if (not OpaqueValues().contains(id)) {
    // Kept where its functions are found: a scope of its own may be gone before the key is.
    auto const *where = &scope;
    while (where->Parent != nullptr and where->LinkedNamespaceSymbol == nullptr) { where = where->Parent; }
    const auto value = Shared<ExpressionAst>(AstDuplicate(*read));
    if (IsConcreteCompId(id)) { OpaqueNodes().emplace(value->GetNodeId(), id); }
    OpaqueValues().emplace(id, OpaqueValue{value, where});
  }
  return key;
}

auto spp::analyse::scopes::ObjectCompKey(
  spp::asts::ObjectInitializerAst const &object, Scope const &scope) -> Opt<CompKey> {
  // One whose own type names it ("cls A { b: B[A()] }") has no end to its attributes, so is opaque inside itself.
  static auto reading = Set<Pair<CompId, Scope const*>>();
  const auto entry = spp::utils::functions::ScopedInsert(
    reading, {InternCompKey(scope.BuiltKeyOf(object)), &scope});
  if (not entry.Inserted()) { return Nullopt; }

  const auto key_of = [&scope](spp::asts::ObjectInitializerAst const &read) -> Opt<CompKey> {
    const auto type = scope.TypeIdOf(*read.Type.Get());
    const auto ref = type != nullptr ? TypeRef::FindOrMake(type, scope) : TypeRef();
    if (ref.Symbol == nullptr or ref.Symbol->IsGn() or ref.Symbol->IsBareTemplate()) { return Nullopt; }

    // The zero of a type written with literals is the literal.
    if (auto zero = utils::comp_time_intrinsics::ZeroKeyOf(ref, scope); zero.has_value()) { return zero; }

    // Every attribute's value, by the attribute it fills. One without all of them is not analysed yet.
    auto attrs = Vec<CompId>(utils::type_members::GetAllAttrs(*ref.Symbol).size(), nullptr);
    for (auto const &arg : read.ArgGroup->Args) {
      // What an "..other" supplies is in the arguments made from it.
      const auto shorthand = arg->To<spp::asts::ObjectInitializerArgumentShorthandAst>();
      if (shorthand != nullptr and shorthand->TokEllipsis != nullptr) { continue; }
      if (not arg->AttrIndex.has_value() or *arg->AttrIndex >= attrs.size()) { return Nullopt; }
      attrs[*arg->AttrIndex] = InternCompKey(RawCompKey(*arg->Val, scope));
    }
    if (genex::any_of(attrs, [](const CompId attr) { return attr == nullptr; })) { return Nullopt; }
    return CompKey::OfObject(TypeIdWord(type), std::move(attrs));
  };
  if (auto key = key_of(object); key.has_value()) { return key; }
  const auto analysed = utils::comp_generics::AnalyseKeyed(object, scope);
  return analysed != nullptr ? key_of(*analysed) : Nullopt;
}

auto spp::analyse::scopes::ConstantNamedBy(ExpressionAst const &expr, Scope const &scope) -> VariableSymbol const* {
  const auto is_ns_access = IsStaticMemberAccess(expr)
    and expr.As<spp::asts::PostfixExpressionAst>()->Operand().To<spp::asts::TypeAst>() == nullptr;
  if (expr.To<spp::asts::IdentifierAst>() == nullptr and not is_ns_access) { return nullptr; }
  auto const *var = scope.FindVarSymbolOutermost(expr).first;
  if (var != nullptr) { var = var->UseTarget(); }
  return var != nullptr and var->Kind == VariableKind::Constant ? var : nullptr;
}

auto spp::analyse::scopes::ConstantCompKey(ExpressionAst const &expr, VariableSymbol const &constant, Scope const &scope) -> CompKey {
  thread_local auto keying = Set<VariableSymbol const*>();
  auto const *const value = constant.CompTimeValue.get();
  if (value == nullptr or constant.ScopeDefinedIn == nullptr or keying.contains(&constant)) {
    return RecordedOpaque(expr, scope);
  }
  const auto entry = spp::utils::functions::ScopedInsert(keying, &constant);
  return *utils::comp_generics::ConstantCompId(constant, *constant.ScopeDefinedIn);
}

auto spp::analyse::scopes::IsBoolOperand(ExpressionAst const &expr, CompKey const &key, Scope const &scope) -> bool {
  using Part = CompKey::Part;
  if (auto const *const paren = expr.To<spp::asts::ParenthesisedExpressionAst>(); paren != nullptr) {
    return IsBoolOperand(*paren->Expr, key, scope);
  }
  if (key.AsBool() != nullptr or expr.To<spp::asts::LogicalExpressionAst>() != nullptr) { return true; }
  if (key.Kind == Part::Op) { return spp::lex::IsBoolYieldingOperator(key.Op); }
  if (key.Kind != Part::Param) { return false; }
  const auto id = expr.To<spp::asts::IdentifierAst>();
  auto const *const var = id != nullptr ? scope.FindVarSymbol(FromPtr(id)) : nullptr;
  return var != nullptr and var->Type != nullptr
    and spp::analyse::utils::type_predicates::IsTypeBool(var->TypeRefIn(scope), scope);
}

auto spp::analyse::scopes::PostfixCompKey(PostfixExpressionAst const &pf, Scope const &scope) -> Opt<CompKey> {
  using namespace spp::asts;

  // "b.not" on a "Bool" is "b == false": the same value, keyed as
  // an operation comp keys already fold, rewrite and spell back.
  // A "not" of anything else is opaque, as a call is.
  if (pf.Op->To<PostfixExpressionOperatorKeywordNotAst>() != nullptr) {
    auto operand = RawCompKey(*pf.Lhs, scope);
    if (not IsBoolOperand(*pf.Lhs, operand, scope)) { return Nullopt; }
    const auto operand_id = InternCompKey(std::move(operand));
    return FoldOrOp(spp::lex::SppTokenType::TK_EQ, operand_id, InternCompKey(CompKey::OfBool(false)));
  }

  // A constant named through a type ("Self::mo_seq_cst",
  // "T::SIZE"). A "Self::n" is also read where its block declares
  // "n", which it does before the block is attached.
  if (const auto member = pf.Op->To<PostfixExpressionOperatorStaticMemberAccessAst>(); member != nullptr) {
    const auto type = pf.Operand().To<TypeAst>();
    if (type == nullptr) { return Nullopt; }
    const auto [owner, self_block] = type->IsSelfType()
      ? SelfOwnerIn(scope)
      : Pair<TypeId, Scope const*>{scope.TypeIdOf(*type), nullptr};
    if (owner == nullptr) { return Nullopt; }
    return *utils::comp_generics::MemberCompId(owner, member->Name->NameId(), FromPtr(self_block));
  }

  const auto access = pf.Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>();
  if (access == nullptr) { return Nullopt; }
  const auto of = InternCompKey(RawCompKey(*pf.Lhs, scope));

  // An element of a pack, a tuple or an array ("ws.0"): the
  // element once the indexed identity has its elements, else the
  // operation "." over it, read through by substitution
  // ("CompElementOf").
  if (const auto index = access->ElementIndex(); index.has_value()) {
    if (const auto element = CompElementOf(of, *index); element != nullptr) { return *element; }
    if (of->Any([](CompKey const &part) { return part.Kind == CompKey::Part::Opaque; })) { return Nullopt; }
    const auto index_value = spp::utils::numbers::IntToApInt(static_cast<std::int64_t>(*index), "uz").value();
    return CompKey::OfOp(spp::lex::SppTokenType::TK_DOT, of, InternCompKey(CompKey::OfInt(index_value, "uz")));
  }

  // An attribute of an object ("k.b"): the value the object gives
  // it, once the object is known.
  if (of->Kind != CompKey::Part::Object) { return Nullopt; }
  auto const *const owner = TypeRef::FindOrMake(TypeIdOfWord(of->Type), scope).Symbol;
  if (owner == nullptr) { return Nullopt; }
  const auto named = utils::type_members::AttrIndicesOf(utils::type_members::GetAllAttrs(*owner), *access->Name);
  if (named.size() != 1 or named[0] >= of->Kids.size()) { return Nullopt; }
  return *of->Kids[named[0]];
}

/// [CHECKED]
auto spp::analyse::scopes::RawCompKey(ExpressionAst const &expr, Scope const &scope) -> CompKey {
  using namespace spp::asts;

  // A literal is its own value, however it is spelled:
  // "0x10_uz" and "16_uz" are one value, as are "1.5_f64"
  // and "1.50_f64". A float is its value in its type's format,
  // as a folded one is ("FoldCompValues"), so "0.1_f32" and
  // "0.05_f32 + 0.05_f32" are one value too. One the type
  // cannot hold is kept as written, for E16.
  if (auto key = spp::analyse::utils::comp_time_intrinsics::ValueKeyOf(expr); key.has_value()) {
    return std::move(*key);
  }
  if (auto const *const lit = expr.To<LiteralAst>(); lit != nullptr and expr.To<ElementsLiteralAst>() == nullptr) {
    return RecordedLiteral(*lit);
  }
  if (auto key = ReadBackKey(expr, scope); key.has_value()) { return std::move(*key); }

  // A "cmp" constant ("k", "ns::k") is its value, keyed where
  // it is declared, as a literal is: "f[k]" and "f[5]" with
  // "cmp k: S32 = 5" are one instantiation.
  if (auto const *const constant = ConstantNamedBy(expr, scope); constant != nullptr) {
    return ConstantCompKey(expr, *constant, scope);
  }

  // A tuple value of elements, recursively interning the
  // inner elements.
  const auto elems_of = [&scope](auto const &elems) {
    auto out = Vec<CompId>();
    for (auto const &elem : elems) { out.push_back(InternCompKey(RawCompKey(*elem, scope))); }
    return out;
  };
  if (const auto tup = expr.To<TupleLiteralAst>(); tup != nullptr) {
    return CompKey::OfTuple(elems_of(tup->Elems));
  }

  // An array value of elements, as a tuple's. A repeated one
  // ("[x; 2_uz]") is the array of its copies once its count is
  // a value, so "[1_u64; 2_uz]" and "[1_u64, 1_u64]" are one
  // value; a count that is not ("[x; k]"), is too large to write
  // out as a key ("kMaxExpandedRepeat"), or is 0 (no elements to
  // rebuild the literal from, "CompAstOf"), keeps its spelling.
  if (const auto arr = expr.To<ArrayLiteralExplicitElementsAst>(); arr != nullptr) {
    return CompKey::OfArray(elems_of(arr->Elems));
  }

  if (const auto rep = expr.To<ArrayLiteralRepeatedElementAst>(); rep != nullptr) {
    const auto size = RawCompKey(*rep->Size.Get(), scope);
    const auto count = U64Of(&size);
    constexpr auto kMaxExpandedRepeat = 4096uz;
    if (count.has_value() and *count > 0 and *count <= kMaxExpandedRepeat) {
      const auto elem = InternCompKey(RawCompKey(*rep->Elem, scope));
      return CompKey::OfArray(Vec<CompId>(static_cast<std::size_t>(*count), elem));
    }
  }

  // For a parenthesis expression, extract the inner
  // expression and generate the node for it.
  if (const auto paren = expr.To<ParenthesisedExpressionAst>(); paren != nullptr) {
    return RawCompKey(*paren->Expr, scope);
  }

  // A value is the same one whatever it is held as.
  if (const auto held = expr.To<HeldValueAst>(); held != nullptr) { return RawCompKey(held->Bare(), scope); }

  // A comp generic is the parameter at the end of its chain
  // of bindings to other generics. A binding to a value is
  // that value: its identity, keyed where it was bound
  // ("BoundCompId"), else its value keyed here.
  if (const auto id = expr.To<IdentifierAst>(); id != nullptr) {
    auto const *var = scope.FindVarSymbol(FromPtr(id));
    if (var == nullptr or not var->IsGn()) { return RecordedOpaque(expr, scope); }
    var = var->AsBound();
    if (var->BoundCompId != nullptr) { return *var->BoundCompId; }
    if (const auto value = var->BoundCompVal(); value != nullptr and value->To<IdentifierAst>() == nullptr) {
      return RawCompKey(*value, scope);
    }
    return CompKey::OfParam(var->ParamId());
  }

  // A chain of comparisons is the "and" of its pairs, as it is
  // lowered: "a < b < c" is "a < b and b < c".
  if (auto const *const binary = expr.To<BinaryExpressionAst>(); binary != nullptr) {
    if (const auto chain = utils::operator_desugaring::ComparisonChainOf(*binary->Lhs, binary->TokOp, *binary->Rhs)) {
      const auto from = [&](this auto const &self, const std::size_t k, const CompId lhs_id) -> CompId {
        const auto rhs_id = InternCompKey(RawCompKey(*chain->Operands[k + 1], scope));
        const auto pair = InternCompKey(FoldOrOp(chain->Ops[k].Kind(), lhs_id, rhs_id));
        if (k + 1 == chain->Ops.size()) { return pair; }
        return utils::comp_generics::ConditionId(
          spp::lex::SppTokenType::KW_AND, pair, [&] { return self(k + 1, rhs_id); });
      };
      return *from(0, InternCompKey(RawCompKey(*chain->Operands[0], scope)));
    }
  }

  // Create a node for a binary expression, creating nodes
  // for the two operands and keeping the token, folded into
  // one value when both operands are values. Not when the
  // right uses names the left binds: that is one value.
  if (const auto op = utils::operator_desugaring::OperationOf(expr);
    op.has_value() and not (expr.To<LogicalExpressionAst>() != nullptr and BindsNames(op->Lhs))) {
    // The operands keyed in order, left then right (as arguments, their order would be unspecified).
    const auto lhs_id = InternCompKey(RawCompKey(op->Lhs, scope));
    if (expr.To<LogicalExpressionAst>() != nullptr) {
      return *utils::comp_generics::ConditionId(
        op->Op, lhs_id, [&] { return InternCompKey(RawCompKey(op->Rhs, scope)); });
    }
    const auto rhs_id = InternCompKey(RawCompKey(op->Rhs, scope));
    return FoldOrOp(op->Op, lhs_id, rhs_id);
  }

  if (const auto pf = expr.To<PostfixExpressionAst>(); pf != nullptr) {
    if (auto key = PostfixCompKey(*pf, scope); key.has_value()) { return std::move(*key); }
  }

  // An object is its type and its attributes' values, once it is
  // analysed: what infers the one, and fills in those left out.
  if (const auto object = expr.To<ObjectInitializerAst>(); object != nullptr) {
    if (auto key = ObjectCompKey(*object, scope); key.has_value()) { return std::move(*key); }
  }

  // A "!zero_type" named as a value ("None") is the object it is analysed into.
  if (const auto type = expr.To<TypeAst>(); type != nullptr) {
    const auto ref = TypeRef::ForKindCheck(*type, scope);
    if (ref.Symbol != nullptr and ref.Symbol->IsZeroType()) {
      return CompKey::OfObject(TypeIdWord(scope.TypeIdOf(*type)), {});
    }
  }

  // Anything else is how it is built ("x.f()").
  return RecordedOpaque(expr, scope);
}

SPP_MOD_BEGIN
/// [CHECKED]
auto spp::analyse::scopes::Scope::CompAstOf(const CompId id) const -> Unique<ExpressionAst> {
  if (id == nullptr) { return nullptr; }
  auto const &node = *id;
  switch (node.Kind) {
    // A value is its literal ("2_uz", "-3_s32", "true"). A float
    // is a value of its type's format, whose decimal terminates,
    // so its literal is exact.
    case CompKey::Part::Value: {
      return utils::comp_time_intrinsics::LiteralOf(node);
    }

    // For a generic comp parameter, get the corresponding
    // variable symbol for the generic parameter id, clone
    // the name, and bind the generic param id to the clone.
    case CompKey::Part::Param: {
      const auto param = FindGnCompParamById(node.ParamId);
      if (param == nullptr) { return nullptr; }
      auto name = AstClone(param->Name.get());
      name->StampCompId(id);
      return name;
    }

    // For a tuple, or a comp pack (an instance binds one to its
    // tuple), convert each element, and then wrap the load inside
    // a tuple literal ast; an array's inside an array literal ast
    // (a repeated one is spelled as its copies).
    case CompKey::Part::Tuple:
    case CompKey::Part::Pack:
    case CompKey::Part::Array: {
      auto values = Vec<Unique<ExpressionAst>>();
      for (const auto elem : node.Kids) {
        auto value = CompAstOf(elem);
        if (value == nullptr) { return nullptr; }
        values.emplace_back(std::move(value));
      }
      if (node.Kind == CompKey::Part::Array) {
        return MakeUnique<ArrayLiteralExplicitElementsAst>(nullptr, std::move(values), nullptr);
      }
      return MakeUnique<TupleLiteralAst>(nullptr, std::move(values), nullptr);
    }

    // An object's attributes each by name, over its type.
    case CompKey::Part::Object: {
      const auto type_id = TypeIdOfWord(node.Type);
      auto type = TypeAstOf(type_id);
      auto const *const sym = TypeRef::FindOrMake(type_id, *this).Symbol;
      if (type == nullptr or sym == nullptr) { return nullptr; }
      const auto attrs = utils::type_members::GetAllAttrs(*sym);
      if (attrs.size() != node.Kids.size()) { return nullptr; }
      auto group = asts::ObjectInitializerArgumentGroupAst::NewEmpty();
      for (auto i = 0uz; i < attrs.size(); ++i) {
        auto value = CompAstOf(node.Kids[i]);
        if (value == nullptr) { return nullptr; }
        auto arg = MakeUnique<asts::ObjectInitializerArgumentKeywordAst>(
          AstCloneShared(spp::get<0>(attrs[i])), std::move(value));
        arg->AttrIndex = i;
        group->Args.emplace_back(std::move(arg));
      }
      return MakeUnique<asts::ObjectInitializerAst>(std::move(type), std::move(group));
    }

    // For a binary expression, convert the two operands,
    // extract the operator token, and build the binary
    // expression back up.
    case CompKey::Part::Op: {
      if (node.Op == spp::lex::SppTokenType::TK_DOT) {
        auto of = CompAstOf(node.Kids[0]);
        const auto index = U64Of(node.Kids[1]);
        if (of == nullptr or not index.has_value()) { return nullptr; }
        return MakeUnique<PostfixExpressionAst>(
          std::move(of), MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
            nullptr, MakeShared<IdentifierAst>(0uz, std::to_string(*index))));
      }
      auto lhs = CompAstOf(node.Kids[0]);
      auto rhs = CompAstOf(node.Kids[1]);
      if (lhs == nullptr or rhs == nullptr) { return nullptr; }
      return utils::operator_desugaring::MakeOperator(
        std::move(lhs), lex::Token(node.Op), std::move(rhs));
    }

    // The opaque expression, or a literal that is no number, don't have a conversion method,
    // so instead, use the static map to grab the value out,
    // and clone the correct target.
    case CompKey::Part::Literal:
    case CompKey::Part::Opaque: {
      const auto hit = OpaqueValues().find(id);
      return hit != OpaqueValues().end() ? AstClone(hit->second.Expr.get()) : nullptr;
    }

    // For a member access, take the interned type off of the
    // comp node, build it back to a type id, and then convert
    // that to a type ast. Then create "Type::value".
    case CompKey::Part::Member: {
      const auto owner = TypeAstOf(TypeIdOfWord(node.Type));
      if (owner == nullptr) { return nullptr; }
      return MakeUnique<PostfixExpressionAst>(
        AstClone(owner.get()), MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(
          nullptr, MakeShared<IdentifierAst>(0uz, node.Name)));
    }

    default:
      Ice(std::format("unhandled comp key part: {}", static_cast<int>(node.Kind)));
  }
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::FoldedCompAstOf(
  ExpressionAst const &value) const -> Unique<ExpressionAst> {
  // Key the value (folding it), and read back only a value: an
  // identity naming anything open would read back as itself.
  const auto id = CompIdOf(value);
  if (IsValueCompId(id)) { return CompAstOf(id); }

  // One naming nothing open that is no value yet ("1_uz / 0_uz")
  // is evaluated, for the error it raises where it is written.
  const auto is_unfolded = id->HasUnread
    or id->Any([](CompKey const &part) { return part.Kind == CompKey::Part::Op; });
  return is_unfolded and IsConcreteCompId(id) ? utils::comp_generics::EvaluateKeyed(id, value, *this) : nullptr;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::CompIdOf(ExpressionAst const &value) const -> CompId {
  // Convert the comp into a comp node, and then intern that into
  // the CompId.
  return InternCompKey(RawCompKey(value, *this));
}

auto spp::analyse::scopes::Scope::BuiltKeyOf(ExpressionAst const &value) const -> CompKey {
  auto walk = KeyWalk(*this, false);
  walk.Describe(const_cast<ExpressionAst&>(value));
  return std::move(walk.Key);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::CompIdOfSymbol(VariableSymbol const &sym) const -> CompId {
  // If there is a comp val bound to the symbol, get its comp
  // id. Otherwise, work off of the param id.
  if (sym.BoundCompId != nullptr) { return sym.BoundCompId; }
  if (const auto bound = sym.BoundCompVal(); bound != nullptr) { return CompIdOf(*bound); }
  return ParamCompId(sym.ParamId());
}

auto spp::analyse::scopes::Scope::SubstituteOpaque(const CompId id, GenericSubst const &subst) -> CompId {
  const auto hit = OpaqueValues().find(id);
  if (hit == OpaqueValues().end() or hit->second.Where == nullptr) { return id; }
  const auto value = hit->second;
  return value.Where->CompIdOf(*utils::expr_parts::ReadExpr(
    *value.Expr, ExprSubst::Across(*value.Where, subst, *value.Where)));
}

SPP_MOD_END
