module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.sup_blocks;
import spp.analyse.errors.diagnostic_sink;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.type_ast;
import spp.asts.type_postfix_expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, ScopeTree);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, SupPrototypeFunctionsAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypePostfixExpressionAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::analyse::scopes, TypeId);

namespace spp::analyse::utils::sup_blocks {
  /// The two templates' patterns, for "BlockBinding" and "IsWithin": each one's head, or, when both are "ext" blocks,
  /// a pack of its head and super class. Null for one that does not key.
  static auto PatternsOf(
    Scope const &tpl_a, Scope const &tpl_b) -> Pair<TypeId, TypeId>;

  /// Whether "a"'s pattern binds "b"'s, read off the templates ("PatternsOf"), "b"'s constraints read when
  /// "check_constraints": "BlockBinding" and "IsWithin".
  static auto UnifyPatterns(
    Scope const &a, Scope const &b, GenericSubst &bindings, bool check_constraints) -> bool;
}

/// [CHECKED]
auto spp::analyse::utils::sup_blocks::IsSupBlock(
  Opt<Ast const&> node) -> bool {
  // Simple multi-cast check.
  return node.has_value() and (
    node->To<SupPrototypeFunctionsAst>() != nullptr or
    node->To<SupPrototypeExtensionAst>() != nullptr);
}

auto spp::analyse::utils::sup_blocks::IsWrittenSupBlock(
  Opt<Ast const&> node) -> bool {
  return IsSupBlock(node) and not AstName(const_cast<Ast&>(*node))->IsCompilerGeneratedType();
}

/// [CHECKED]
auto spp::analyse::utils::sup_blocks::EnclosingSupBlock(
  Scope const &scope) -> Scope const* {
  // Get the ancestral scope whose node is a sup or sup-ext
  // block, and the name is compiler generated. This is wrapping
  // the overload set of function prototype asts.
  for (auto const *s = &scope; s != nullptr; s = s->Parent) {
    if (IsWrittenSupBlock(FromPtr(s->AstNode))) { return s; }
  }
  return nullptr;
}

auto spp::analyse::utils::sup_blocks::OwnerSymOf(
  Scope const &block) -> TypeSymbol* {
  return IsSupBlock(FromPtr(block.AstNode)) ? block.FindHeadSymbol(*AstName(*block.AstNode)) : nullptr;
}

auto spp::analyse::utils::sup_blocks::SuperClsIdOf(
  Scope const &block) -> TypeId {
  auto const *const ext = asts::AstAs<SupPrototypeExtensionAst>(block.AstNode);
  return ext != nullptr ? block.TypeIdOf(*ext->SuperCls) : nullptr;
}

auto spp::analyse::utils::sup_blocks::SuperClsScopeOf(
  Scope const &block) -> Scope* {
  auto const *const ext = asts::AstAs<SupPrototypeExtensionAst>(block.AstNode);
  auto const *const sym = ext != nullptr ? block.FindTypeSymbol(FromPtr(ext->SuperCls.get())) : nullptr;
  return sym != nullptr ? sym->LinkedScope : nullptr;
}

auto spp::analyse::utils::sup_blocks::GnParamsOf(
  Scope const &block) -> GenericParameterGroupAst const* {
  if (const auto fns = AstAs<SupPrototypeFunctionsAst>(block.AstNode); fns != nullptr) {
    return fns->GnParamGroup.get();
  }
  if (const auto ext = AstAs<SupPrototypeExtensionAst>(block.AstNode); ext != nullptr) {
    return ext->GnParamGroup.get();
  }
  return nullptr;
}

auto spp::analyse::utils::sup_blocks::CallBoundParamsOf(
  Scope const &block) -> Vec<std::uint64_t> {
  auto const &tpl = block.NonGnScope != nullptr ? *block.NonGnScope : block;
  auto const *const params = GnParamsOf(tpl);
  const auto head = tpl.HeadTypeId();
  if (params == nullptr or head == nullptr) { return {}; }
  auto const &named = scopes::ParamsNamedBy(head);
  auto out = Vec<std::uint64_t>();
  for (auto const &param : params->Params) {
    if (not named.Has(param->ParamId())) { out.emplace_back(param->ParamId()); }
  }
  return out;
}

auto spp::analyse::utils::sup_blocks::PatternsOf(
  Scope const &tpl_a, Scope const &tpl_b) -> Pair<TypeId, TypeId> {
  // The head, and the super class with it when both are "ext" blocks, as one pack: unified in one pass, so a
  // parameter the super class binds is bound before any constraint is read.
  const auto head_a = tpl_a.HeadTypeId();
  const auto head_b = tpl_b.HeadTypeId();
  auto const *const ext_a = AstAs<SupPrototypeExtensionAst>(tpl_a.AstNode);
  auto const *const ext_b = AstAs<SupPrototypeExtensionAst>(tpl_b.AstNode);
  if (head_a == nullptr or head_b == nullptr or ext_a == nullptr or ext_b == nullptr) { return {head_a, head_b}; }
  const auto super_a = SuperClsIdOf(tpl_a);
  const auto super_b = SuperClsIdOf(tpl_b);
  if (super_a == nullptr or super_b == nullptr) { return {nullptr, nullptr}; }
  return {scopes::PackIdOf({head_a, super_a}), scopes::PackIdOf({head_b, super_b})};
}

auto spp::analyse::utils::sup_blocks::UnifyPatterns(
  Scope const &a, Scope const &b, GenericSubst &bindings, const bool check_constraints) -> bool {
  auto const &tpl_a = *a.NonGnScope;
  auto const &tpl_b = *b.NonGnScope;
  const auto [a_id, b_id] = PatternsOf(tpl_a, tpl_b);
  return a_id != nullptr and b_id != nullptr
    and scopes::UnifyTypeIds(a_id, b_id, tpl_a, tpl_b, bindings, false, check_constraints);
}

auto spp::analyse::utils::sup_blocks::BlockBinding(
  Scope const &a, Scope const &b) -> Opt<GenericSubst> {
  auto bindings = GenericSubst();
  return UnifyPatterns(a, b, bindings, false) ? Opt<GenericSubst>(std::move(bindings)) : Nullopt;
}

auto spp::analyse::utils::sup_blocks::IsWithin(
  Scope const &a, Scope const &b, GenericSubst &bindings) -> bool {
  return UnifyPatterns(a, b, bindings, true);
}

auto spp::analyse::utils::sup_blocks::CheckGnParams(
  GenericParameterGroupAst const &params, Vec<TypeAst const*> const &naming_types,
  ScopeManager const &sm) -> void {
  using errors::SppSuperimpositionOptionalGenericParameterError;
  using errors::SppSuperimpositionUnconstrainedGenericParameterError;
  const auto optional = params.GetOptionalParams();
  RaiseIf<SppSuperimpositionOptionalGenericParameterError>(not optional.empty(), ERR_ARGS(*optional[0]));
  if (naming_types.empty()) { return; }

  const auto unconstrained = params.Params
    | genex::views::ptr
    | genex::views::filter([&](auto const *param) {
      return not genex::any_of(naming_types, [&](auto const *type) {
        return type_predicates::DoesTypeNameAGnParam(*type, *param, *sm.CurrentScope);
      });
    })
    | genex::to<Vec>();
  RaiseIf<SppSuperimpositionUnconstrainedGenericParameterError>(not unconstrained.empty(), ERR_ARGS(*unconstrained[0]));
}

auto spp::analyse::utils::sup_blocks::LoadTarget(
  Ast const &block, Shared<TypeAst> &name, ScopeManager &sm, CompilerMetaData &meta) -> TypeSymbol* {
  const auto written = name;
  name->Stage7_AnalyseSemantics(sm, meta);
  RaiseIf<errors::SppSecondClassBorrowViolationError>(
    type_predicates::IsTypeBorrowed(*name, *sm.CurrentScope),
    ERR_ARGS(block, *name, "superimposition type"));

  // A "$" mock keeps its bare name: it is declared in the
  // module of the mock class it names.
  name = sm.CurrentScope->FindTypeSymbol(FromPtr(name.get()))->FqName(true)->WithSourceSpanOf(*name);

  const auto base_sym = sm.CurrentScope->FindHeadSymbol(*name);
  auto const &over = base_sym->IsGn() ? sm.Tree().GnSupBlocks : sm.Tree().SupBlocksOf(*base_sym);
  if (IsFiledBlock(*sm.CurrentScope) and not genex::contains(over, sm.CurrentScope)) {
    // A nested type is found through its owner's blocks, which are only
    // attached once every block is filed: written, or an alias's target.
    auto const *const head = sm.CurrentScope->FindHeadSymbol(*written);
    RaiseIf<errors::SppFeatureNotYetSupportedError>(
      written->To<TypePostfixExpressionAst>() != nullptr or (head != nullptr and head->Alias != nullptr),
      ERR_ARGS(errors::NotYetSupportedFeature::SupBlockOverNestedType, block, *written));
    spp::Ice(*name, *sm.CurrentScope, "a sup block is not filed over the type its header names");
  }

  self_type::RegisterSelf(*name, sm);
  return base_sym;
}

auto spp::analyse::utils::sup_blocks::IsFiledBlock(
  Scope const &scope) -> bool {
  // A method's "$" mock block sits inside its "sup" block
  // rather than the module, and still reaches its mock class.
  return IsSupBlock(FromPtr(scope.AstNode))
    and (scope.Parent == scope.GetParentModule() or AstName(*scope.AstNode)->IsCompilerGeneratedType());
}

auto spp::analyse::utils::sup_blocks::FileBlocks(
  ScopeTree &tree) -> void {
  const auto file = [&](auto const &self, Scope &scope) -> void {
    if (IsFiledBlock(scope)) {
      // An alias is linked to its target as it is found. A name that is not
      // found is the header's error.
      auto const *base = scope.FindHeadSymbol(*AstName(*scope.AstNode));
      if (base != nullptr and base->Alias != nullptr) {
        base = base->LinkedScope != nullptr ? TypeRef::ForKindCheck(*base->LinkedScope).Template() : nullptr;
      }
      if (base != nullptr) {
        auto &blocks = base->IsGn() ? tree.GnSupBlocks : tree.NormalSupBlocks[const_cast<TypeSymbol*>(base)];
        blocks.emplace_back(&scope);
      }
    }
    for (auto const &child : scope.Children) { self(self, *child); }
  };
  file(file, *tree.Global);
}

auto spp::analyse::utils::sup_blocks::HeaderPartOf(
  Scope const &block) -> on_demand::DeclPart const& {
  auto const *const ext = AstAs<SupPrototypeExtensionAst>(block.AstNode);
  return ext != nullptr ? ext->HeaderPart() : AstAs<SupPrototypeFunctionsAst>(block.AstNode)->HeaderPart();
}

auto spp::analyse::utils::sup_blocks::HasFailed(
  Scope const &block) -> bool {
  if (HeaderPartOf(block).HasFailed()) { return true; }
  auto const *const outer = block.Parent;
  return outer != nullptr and IsWrittenSupBlock(FromPtr(outer->AstNode)) and HeaderPartOf(*outer).HasFailed();
}

auto spp::analyse::utils::sup_blocks::QueryHeader(
  Scope const &block, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  if (const auto ext = AstAs<SupPrototypeExtensionAst>(block.AstNode); ext != nullptr) { ext->QueryHeader(sm, meta); }
  else { AstAs<SupPrototypeFunctionsAst>(block.AstNode)->QueryHeader(sm, meta); }
}

auto spp::analyse::utils::sup_blocks::QueryHeaders(
  ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  // By index, as a header can make instances, which are added to the tree.
  const auto query = [&](auto const &self, Scope const &scope) -> void {
    // What is inside a block whose header failed has no "Self".
    if (IsSupBlock(FromPtr(scope.AstNode)) and not errors::diagnostic_sink::Recover(
      *scope.AstNode, [&] { QueryHeader(scope, sm, meta); })) { return; }
    for (auto i = 0uz; i < scope.Children.size(); ++i) { self(self, *scope.Children[i]); }
  };
  query(query, *sm.GlobalScope());
}

auto spp::analyse::utils::sup_blocks::QueryEnclosingHeader(
  Scope const &mock, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  auto const &outer = *mock.Parent;
  if (IsWrittenSupBlock(FromPtr(outer.AstNode)) and not HeaderPartOf(outer).HasBegun()) {
    QueryHeader(outer, sm, meta);
  }
}
