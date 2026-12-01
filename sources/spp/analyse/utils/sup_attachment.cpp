module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.sup_attachment;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_iterator;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_blocks;
import spp.asts.ast;
import spp.asts.cmp_statement_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);

using namespace spp::analyse::scopes;
using namespace spp::asts;
using spp::asts::meta::CompilerMetaData;

namespace spp::analyse::utils::sup_attachment {
  namespace {
    /// The "type" and "cmp" statements a "sup" scope declares,
    /// extracted once.
    struct SupStatements {
      Vec<TypeStatementAst const*> Types;
      Vec<CmpStatementAst const*> Cmps;
    };

    /// The narrowest of a set of members ("OrderOf"); with none, a
    /// pair neither of which is the narrower, for an error to name.
    struct MemberOrder {
      Opt<std::size_t> Narrowest;
      Pair<std::size_t, std::size_t> Clash;
    };
  }

  /// Types in sup-matches are already constrained to the same
  /// base-type, to save on massive amounts of type-matching;
  /// that's the "coarse" check. The refined check includes
  /// generics and constraints, by identity: "pattern" is keyed
  /// where its parameters are parameters (the template block),
  /// and its constraints are read in "pattern_scope" (the block
  /// instantiated with what the first match bound). A generic
  /// type ("T" itself) is what the pattern binds instead.
  static auto SupPatternApplies(
    TypeSymbol const &type_sym, const TypeId type, Scope const &type_scope,
    const TypeId pattern, Scope const &pattern_scope,
    GenericSubst &bindings,
    const bool check_constraints) -> bool;

  /// Whether a sup block is over a pack: its head names its variadic
  /// parameter ("sup [..Items] Tup[Items]"). A pack only a call binds
  /// ("sup [..Ts] A ext FunMut[Tup[Ts], R]", "CallBoundParamsOf") is not:
  /// as a single such parameter, it leaves the block as written.
  static auto DoesSupHeadNameAPack(
    Scope const &sup_scope)
    -> bool;

  /// Check if any of the generics on a sup block contain
  /// constraints, which open up an additional check. If this is
  /// false, then an extra (expensive) check is avoided, which
  /// is why we bother checking in the first place.
  static auto SupConstrainsItsParams(
    Scope const &sup_scope) -> bool;

  /// Cache sup statement group against the sup scope they
  /// were found in as an optimisation.
  static auto SupStatementsCache() -> Map<Scope const*, SupStatements>&;

  /// Extract the sup statements of a sup block. This doesn't
  /// do any conflict checking, just extraction.
  static auto SupStatementsOf(Scope const *scope) -> SupStatements const&;

  /// Of "count" members of one name (or super class, or signature)
  /// reached through blocks at one level, the one "within" every
  /// other and with none within it: the narrowest, which the
  /// instance takes ("MemberOrder").
  static auto OrderOf(
    std::size_t count, FuncRef<bool(std::size_t, std::size_t)> within) -> MemberOrder;

  /// Settle the members an instance reaches through more than one
  /// of the blocks attached to it at one level, by one rule for
  /// every kind: of the blocks declaring one member (an "ext" of
  /// one super class, a "type" or "cmp" statement of one name, a
  /// method of one signature), the narrowest ("OrderOf": by
  /// "sup_blocks::IsWithin", "fn_signatures::IsWithin" for a
  /// method) is the instance's, and with none it is an error: E60,
  /// a duplicate, E23. The others of an "ext" are detached; a
  /// statement's are shadowed, the narrowest's block placed before
  /// theirs, as a lookup takes the first ("FindInSupScopesByName");
  /// a method's stay, and each call chooses the narrowest
  /// ("overload_resolution::SelectBestRanked").
  static auto SettleMemberClashes(
    Scope &scope, Vec<Pair<Scope*, Scope*>> &attached_cls_scopes) -> void;

  /// Move "block", with the class scope attached with it, to just
  /// before "before" in "scope"'s direct sup scopes.
  static auto MoveSupScopeBefore(
    Scope &scope, Scope *block, Scope const *before, Vec<Pair<Scope*, Scope*>> const &attached_cls_scopes) -> void;

  /// Whether a block's comp parameters meet their constraints with
  /// what the match bound them to ("bindings"), read where the
  /// matched type is ("read_in"): a block whose constraint the type
  /// fails does not attach, as one whose type constraint it fails
  /// does not. On a type naming an enclosing generic's parameters,
  /// met only where their constraints imply it.
  static auto SupMeetsCompConstraints(
    Scope const &sup_scope, GenericSubst const &bindings, Scope const &read_in,
    ScopeManager const &sm, CompilerMetaData *meta) -> bool;

  /// A generic type parameter's super scopes: the scopes of the
  /// types its constraints name ("TypeSymbol::TypeConstraints",
  /// read where it is declared), an alias followed to the
  /// instance it names ("T: S32" is "SizedInteger[w=32_u32,
  /// signed=true]", not the template "S32" links), made if it is
  /// not yet. Read once every alias is resolved, at the start of
  /// the sweep: before then an alias links its target's template,
  /// which every instance would meet.
  static auto AttachGnConstraintScopes(
    Scope &dummy_scope) -> void;

  static auto CoalesceMethodMock(
        Scope &scope, ScopeManager const &sm) -> void;

  /// Take "block" off "scope"'s direct sup scopes, with the class
  /// scope it was attached with ("attached_cls_scopes", block to
  /// class scope): a narrower twin replaces it.
  static auto DetachSupScope(
    Scope &scope, Scope const &block, Vec<Pair<Scope*, Scope*>> &attached_cls_scopes) -> void;

  static auto AttachSpecificSuperScopesImpl(
    Scope &scope, Vec<Scope*> const &sup_scopes, ScopeManager const &sm, CompilerMetaData *meta) -> void;

  /// Attach every type's super scopes but the "$" mocks', checking
  /// each generic constraint as it is attached. A constraint is
  /// checked against the constrained type's own super scopes, which
  /// critically may not be attached yet - so while this runs,
  /// reading a scope's super scopes attaches them first, and no
  /// check reads a half-built graph.
  static auto SweepSuperScopes(ScopeManager &sm, CompilerMetaData *meta) -> void;
}

auto spp::analyse::utils::sup_attachment::SupPatternApplies(
  TypeSymbol const &type_sym, const TypeId type, Scope const &type_scope,
  const TypeId pattern, Scope const &pattern_scope,
  GenericSubst &bindings,
  const bool check_constraints) -> bool {
  return type_sym.IsGn()
    ? UnifyTypeIds(pattern, type, pattern_scope, type_scope, bindings, false, check_constraints)
    : UnifyTypeIds(type, pattern, type_scope, pattern_scope, bindings, false, check_constraints);
}

auto spp::analyse::utils::sup_attachment::DoesSupHeadNameAPack(
  Scope const &sup_scope)
  -> bool {
  const auto params = sup_blocks::GnParamsOf(sup_scope);
  auto const *const pack = params != nullptr ? params->GetVariadicParam() : nullptr;
  return pack != nullptr and not genex::contains(sup_blocks::CallBoundParamsOf(sup_scope), pack->ParamId());
}

auto spp::analyse::utils::sup_attachment::SupConstrainsItsParams(
  Scope const &sup_scope) -> bool {
  // Collect the generics on the sup block.
  auto const *params = sup_blocks::GnParamsOf(sup_scope);
  if (params == nullptr) { return false; }

  // Check if any of the generics have constraints.
  return genex::any_of(params->GetTypeParams(), [](auto const *p) {
    return not p->TypeConstraints->Constraints.empty();
  });
}

auto spp::analyse::utils::sup_attachment::SupStatementsCache() -> Map<Scope const*, SupStatements>& {
  static auto cache = Map<Scope const*, SupStatements>();
  return cache;
}

auto spp::analyse::utils::sup_attachment::SupStatementsOf(Scope const *scope) -> SupStatements const& {
  // Get the cache, and use it if there is an entry for the
  // requested scope.
  auto &cache = SupStatementsCache();
  if (const auto hit = cache.find(scope); hit != cache.end()) { return hit->second; }

  // Otherwise, we need to generate the mapping and inject it
  // into the cache.
  auto found = SupStatements();
  for (const auto member : AstBody(scope->AstNode)) {
    if (const auto type_stmt = member->To<TypeStatementAst>();
      type_stmt != nullptr) {
      found.Types.emplace_back(type_stmt);
    }
    else if (const auto cmp_stmt = member->To<CmpStatementAst>();
      cmp_stmt != nullptr and not cmp_stmt->Type->IsCompilerGeneratedType()) {
      found.Cmps.emplace_back(cmp_stmt);
    }
  }

  // Cache and return the mapping.
  return cache.emplace(scope, std::move(found)).first->second;
}

auto spp::analyse::utils::sup_attachment::CoalesceMethodMock(
      Scope &scope, ScopeManager const &sm) -> void {
  // Sanity guard on symbol type; we only want to hit $MockTypes
  // here, and do an ast check too.
  if (scope.LinkedTypeSymbol == nullptr or scope.LinkedTypeSymbol->Kind != TypeKind::FnMock
    or scope.Parent == nullptr) { return; }
  const auto sup_node = scope.Parent->AstNode;
  if (AstAs<SupPrototypeFunctionsAst>(sup_node) == nullptr and AstAs<SupPrototypeExtensionAst>(sup_node) == nullptr) {
    return;
  }

  // The owner's other sup-blocks. A block of an instantiation ("Box[S32]") has its own mock, so its siblings are the
  // instantiation's blocks, whose mocks are typed in its terms; a template's are the blocks registered for the type
  // being superimposed over. There might be none, in which case, return early too.
  auto owner_blocks = Vec<Scope*>();
  auto const *const self_sym = scope.Parent->FindSelfSymbol(true);
  auto *const owner_scope = self_sym != nullptr ? self_sym->LinkedScope : nullptr;
  if (owner_scope != nullptr and owner_scope->LinkedTypeSymbol != nullptr
    and owner_scope->LinkedTypeSymbol->InstanceOf != nullptr) {
    ignore = owner_scope->GetSupScopes();
    for (auto *const block : owner_scope->DirectSupScopes) {
      if (AstAs<SupPrototypeFunctionsAst>(block->AstNode) != nullptr
        or AstAs<SupPrototypeExtensionAst>(block->AstNode) != nullptr) { owner_blocks.emplace_back(block); }
    }
  }
  else if (const auto owner_sym = scope.Parent->FindHeadSymbol(*AstName(sup_node));
    owner_sym != nullptr) {
    if (const auto it = sm.Tree().NormalSupBlocks.find(owner_sym); it != sm.Tree().NormalSupBlocks.end()) {
      owner_blocks = it->second;
    }
  }
  if (owner_blocks.empty()) { return; }

  // Get the mock name, like $MockType for "fun mock_type()"
  // overloads, and begin iterating the matching sup blocks.
  const auto mock_name = scope.LinkedTypeSymbol->Name->WithoutGns();
  for (const auto block : owner_blocks) {
    if (block == scope.Parent) { continue; }
    const auto sibling = block->FindTypeSymbol(mock_name.get(), true, false);
    if (sibling == nullptr or sibling == scope.LinkedTypeSymbol.get()) { continue; }
    const auto sibling_blocks = sm.Tree().NormalSupBlocks.find(sibling);
    if (sibling_blocks == sm.Tree().NormalSupBlocks.end()) { continue; }

    for (auto *ext_scope : sibling_blocks->second) {
      const auto ext = AstAs<SupPrototypeExtensionAst>(ext_scope->AstNode);
      if (ext == nullptr or genex::contains(scope.DirectSupScopes, ext_scope)) { continue; }
      BumpTypeStructureGeneration();
      scope.DirectSupScopes.emplace_back(ext_scope);
      if (const auto fn_sym = ext_scope->FindTypeSymbol(ext->SuperCls.get());
        fn_sym != nullptr and fn_sym->LinkedScope != nullptr
        and not genex::contains(scope.DirectSupScopes, fn_sym->LinkedScope)) {
        scope.DirectSupScopes.emplace_back(fn_sym->LinkedScope);
      }
    }
  }
}

auto spp::analyse::utils::sup_attachment::SupMeetsCompConstraints(
  Scope const &sup_scope, GenericSubst const &bindings, Scope const &read_in,
  ScopeManager const &sm, CompilerMetaData *meta) -> bool {
  auto const *const params = sup_blocks::GnParamsOf(sup_scope);
  if (params == nullptr) { return true; }

  // A parameter only a call binds (an "ext" block's "that_w" in "From[F[that_w]]", "CallBoundParamsOf") has its
  // atoms checked where the call infers it, and the block attaches whatever they say.
  const auto left_to_use = sup_blocks::CallBoundParamsOf(sup_scope);
  for (auto const *const param : params->GetCompParams()) {
    if (param->GetCompConstraints().empty()) { continue; }
    auto tm = sm.NewManagerAt(const_cast<Scope*>(&read_in));
    const auto _meta_guard = asts::meta::MetaGuard(meta);
    if (comp_constraints::FindUnmetCompConstraint(*param, sup_scope, bindings, tm, *meta, left_to_use).has_value()) {
      return false;
    }
  }
  return true;
}

auto spp::analyse::utils::sup_attachment::AttachGnConstraintScopes(
  Scope &dummy_scope) -> void {
  auto const &sym = *dummy_scope.LinkedTypeSymbol;
  BumpTypeStructureGeneration();
  dummy_scope.DirectSupScopes.clear();
  for (auto const &constraint : sym.TypeConstraints) {
    auto const *const named = TypeRef::Of(*constraint, *sym.ScopeDefinedIn).Symbol;
    if (named != nullptr and named->LinkedScope != nullptr) {
      dummy_scope.DirectSupScopes.emplace_back(named->LinkedScope);
    }
  }
}

auto spp::analyse::utils::sup_attachment::OrderOf(
  const std::size_t count, FuncRef<bool(std::size_t, std::size_t)> within) -> MemberOrder {
  auto order = MemberOrder{.Narrowest = Nullopt, .Clash = {0, count > 1 ? 1 : 0}};
  for (auto i = 0uz; i < count; ++i) {
    auto narrowest = true;
    for (auto j = 0uz; j < count and narrowest; ++j) {
      narrowest = i == j or (within(i, j) and not within(j, i));
    }
    if (narrowest) {
      order.Narrowest = i;
      return order;
    }
  }

  // No narrowest: two of the minimal ones are unordered, or each within the other.
  for (auto i = 0uz; i < count; ++i) {
    for (auto j = i + 1; j < count; ++j) {
      if (within(i, j) == within(j, i)) {
        order.Clash = {i, j};
        return order;
      }
    }
  }
  return order;
}

auto spp::analyse::utils::sup_attachment::SettleMemberClashes(
  Scope &scope, Vec<Pair<Scope*, Scope*>> &attached_cls_scopes) -> void {
  // The blocks attached at this level, as written ("$" mocks' own are none of them).
  const auto blocks_of = [&] {
    return scope.DirectSupScopes
      | genex::views::filter([](auto const *s) {
        return (AstAs<SupPrototypeExtensionAst>(s->AstNode) != nullptr
          or AstAs<SupPrototypeFunctionsAst>(s->AstNode) != nullptr)
          and not AstName(s->AstNode)->IsCompilerGeneratedType();
      })
      | genex::to<Vec>();
  };
  const auto block_within = [](Vec<Scope*> const &group) {
    return [&group](const std::size_t i, const std::size_t j) {
      auto bindings = GenericSubst();
      return sup_blocks::IsWithin(*group[i], *group[j], bindings);
    };
  };

  // Blocks with a parameter only a call binds ("CallBoundParamsOf") are one member only once the call binds it: at the
  // instance, only two each within the other are an error (no call could choose); the call picks among the rest.
  const auto call_bound = [](Scope const *block) { return not sup_blocks::CallBoundParamsOf(*block).empty(); };
  const auto equivalent_pair = [](const std::size_t count, FuncRef<bool(std::size_t, std::size_t)> within) {
    for (auto i = 0uz; i < count; ++i) {
      for (auto j = i + 1; j < count; ++j) {
        if (within(i, j) and within(j, i)) { return Opt<Pair<std::size_t, std::size_t>>{{i, j}}; }
      }
    }
    return Opt<Pair<std::size_t, std::size_t>>{};
  };

  // An "ext" of one super class: the narrowest stays attached, the others are detached. Supers are one where they
  // are the same here but for call-bound parameters, which match each other ("From[X[b]]" in two blocks): they unify
  // binding only those. Anything else still open (a template's own head parameters) is compared by identity.
  const auto same_but_call_bound = [](TypeId given, Scope const &given_block, TypeId declared, Scope const &block) {
    auto bound = GenericSubst();
    if (not UnifyTypeIds(given, declared, given_block, block, bound, false, false)) { return false; }
    const auto free = sup_blocks::CallBoundParamsOf(block);
    return genex::all_of(bound.TypeParams, [&](auto const &b) { return genex::contains(free, b.first); })
      and genex::all_of(bound.CompParams, [&](auto const &b) { return genex::contains(free, b.first); });
  };
  auto groups = Vec<Vec<Scope*>>();
  for (auto *const block : blocks_of()) {
    auto const *const ext = AstAs<SupPrototypeExtensionAst>(block->AstNode);
    const auto super_id = ext != nullptr ? block->TypeIdOf(*ext->SuperCls) : nullptr;
    if (super_id == nullptr) { continue; }
    const auto same_super = [&](Vec<Scope*> const &group) {
      auto const *const rep = group[0];
      const auto rep_id = rep->TypeIdOf(*AstAs<SupPrototypeExtensionAst>(rep->AstNode)->SuperCls);
      return rep_id == super_id or (rep_id != nullptr and same_but_call_bound(super_id, *block, rep_id, *rep));
    };
    if (const auto it = genex::find_if(groups, same_super); it != groups.end()) { it->emplace_back(block); }
    else { groups.emplace_back(Vec<Scope*>{block}); }
  }
  for (auto const &group : groups) {
    if (group.size() < 2) { continue; }
    if (genex::any_of(group, call_bound)) {
      if (const auto pair = equivalent_pair(group.size(), block_within(group)); pair.has_value()) {
        Raise<errors::SppSuperimpositionDoubleExtensionError>(ERR_ARGS(
          *AstAs<SupPrototypeExtensionAst>(group[pair->first]->AstNode)->SuperCls,
          *AstAs<SupPrototypeExtensionAst>(group[pair->second]->AstNode)->SuperCls));
      }
      continue;
    }
    const auto [narrowest, clash] = OrderOf(group.size(), block_within(group));
    if (not narrowest.has_value()) {
      Raise<errors::SppSuperimpositionDoubleExtensionError>(ERR_ARGS(
        *AstAs<SupPrototypeExtensionAst>(group[clash.first]->AstNode)->SuperCls,
        *AstAs<SupPrototypeExtensionAst>(group[clash.second]->AstNode)->SuperCls));
    }
    for (auto i = 0uz; i < group.size(); ++i) {
      if (i != *narrowest) { DetachSupScope(scope, *group[i], attached_cls_scopes); }
    }
  }

  // A "type" or "cmp" statement of one name: the narrowest's block goes before the others', which it shadows.
  const auto blocks = blocks_of();
  auto by_name = Map<Str, Vec<Pair<Scope*, Ast const*>>>();
  auto name_order = Vec<Str>();
  const auto declare = [&](Str key, Scope *block, Ast const *name) {
    if (not by_name.contains(key)) { name_order.emplace_back(key); }
    by_name[key].emplace_back(block, name);
  };
  for (auto *const block : blocks) {
    auto const &statements = SupStatementsOf(block);
    for (auto const *const type_stmt : statements.Types) {
      declare("type " + type_stmt->NewType->ToString(), block, type_stmt->NewType.get());
    }
    for (auto const *const cmp_stmt : statements.Cmps) {
      declare("cmp " + cmp_stmt->Name->Val, block, cmp_stmt->Name.get());
    }
  }
  for (auto const &key : name_order) {
    auto const &declared = by_name[key];
    if (declared.size() < 2) { continue; }
    const auto group = declared | genex::views::transform([](auto const &d) { return d.first; }) | genex::to<Vec>();
    const auto [narrowest, clash] = OrderOf(group.size(), block_within(group));
    RaiseIf<errors::SppIdentifierDuplicateError>(
      not narrowest.has_value(),
      ERR_ARGS(*declared[clash.first].second, *declared[clash.second].second,
        key.starts_with("type ") ? "associated type" : "comptime constant"));
    for (auto i = 0uz; i < group.size(); ++i) {
      if (i != *narrowest) { MoveSupScopeBefore(scope, group[*narrowest], group[i], attached_cls_scopes); }
    }
  }

  // A method of one signature: the narrowest is chosen at each call; with none, no call could choose (E23).
  auto method_names = Map<Str, Pair<Shared<IdentifierAst>, Vec<Scope const*>>>();
  for (auto const *const block : blocks) {
    for (auto *const sup_ast : AstBody(block->AstNode) | genex::views::cast_dynamic<SupPrototypeExtensionAst*>) {
      auto const *const proto = AstBody(sup_ast)[0]->To<FunctionPrototypeAst>();
      if (proto == nullptr) { continue; }
      auto &[name, declaring] = method_names[proto->Name->Val];
      if (name == nullptr) { name = proto->Name; }
      if (not genex::contains(declaring, block)) { declaring.emplace_back(block); }
    }
  }
  for (auto const &[_, named] : method_names) {
    auto const &[name, declaring] = named;
    if (declaring.size() < 2) { continue; }
    const auto entries = overload_resolution::MethodsOf(scope, *name)
      | genex::views::filter([&](auto const &e) { return genex::contains(declaring, e.ReachedThrough); })
      | genex::to<Vec>();
    // Those a call takes alike ("fn_signatures::CallsAlike", as a declaration's conflict is judged), each paired with
    // the method it was found alike to.
    for (auto const &entry : entries) {
      auto clash = Vec<overload_resolution::MethodEntry>{entry};
      for (auto const &other : entries) {
        if (other.ReachedThrough != entry.ReachedThrough and fn_signatures::CallsAlike(
          *entry.Proto, *entry.FnScope, *other.Proto, *other.ReachedThrough).has_value()) { clash.emplace_back(other); }
      }
      if (clash.size() < 2) { continue; }
      const auto within = [&](const std::size_t i, const std::size_t j) {
        auto const &[a, b] = Pair{clash[i], clash[j]};
        const auto alike = fn_signatures::CallsAlike(*a.Proto, *a.FnScope, *b.Proto, *b.ReachedThrough);
        return alike.has_value() and fn_signatures::IsWithin(*a.Proto, alike->first, *b.Proto, alike->second);
      };
      if (genex::any_of(clash, [&](auto const &e) { return call_bound(e.ReachedThrough); })) {
        if (const auto pair = equivalent_pair(clash.size(), within); pair.has_value()) {
          Raise<errors::SppFunctionPrototypeConflictError>(
            ERR_ARGS(*clash[pair->first].Proto, *clash[pair->second].Proto));
        }
        continue;
      }
      const auto [narrowest, pair] = OrderOf(clash.size(), within);
      RaiseIf<errors::SppFunctionPrototypeConflictError>(
        not narrowest.has_value(),
        ERR_ARGS(*clash[pair.first].Proto, *clash[pair.second].Proto));
    }
  }
}

auto spp::analyse::utils::sup_attachment::MoveSupScopeBefore(
  Scope &scope, Scope *block, Scope const *before, Vec<Pair<Scope*, Scope*>> const &attached_cls_scopes) -> void {
  auto &sups = scope.DirectSupScopes;
  const auto at = [&](Scope const *s) { return std::find(sups.begin(), sups.end(), s) - sups.begin(); };
  if (at(block) < at(before)) { return; }
  auto moved = Vec<Scope*>{block};
  for (auto const &[attached, cls_scope] : attached_cls_scopes) {
    if (attached == block) { moved.emplace_back(cls_scope); }
  }
  BumpTypeStructureGeneration();
  for (auto const *const s : moved) { std::erase(sups, s); }
  sups.insert(sups.begin() + at(before), moved.begin(), moved.end());
}

auto spp::analyse::utils::sup_attachment::DetachSupScope(
  Scope &scope, Scope const &block, Vec<Pair<Scope*, Scope*>> &attached_cls_scopes) -> void {
  BumpTypeStructureGeneration();
  std::erase(scope.DirectSupScopes, &block);
  std::erase_if(attached_cls_scopes, [&](auto const &entry) {
    if (entry.first != &block) { return false; }
    if (const auto it = std::find(scope.DirectSupScopes.begin(), scope.DirectSupScopes.end(), entry.second);
      it != scope.DirectSupScopes.end()) {
      scope.DirectSupScopes.erase(it);
    }
    return true;
  });
}

auto spp::analyse::utils::sup_attachment::AttachSpecificSuperScopesImpl(
  Scope &scope, Vec<Scope*> const &sup_scopes, ScopeManager const &sm, CompilerMetaData *meta) -> void {
  using utils::monomorphization::MakeSupInstance;
  if (sup_scopes.empty()) { return; }

  // Clear the sup scopes list.
  BumpTypeStructureGeneration();
  scope.DirectSupScopes.clear();

  // Matched as a pattern: a template as itself over its own
  // parameters ("GnSelfId"). For example, from Vec, get
  // Vec[T=T]. Grab other metadata.
  auto const &cls_sym = scope.LinkedTypeSymbol;
  const auto is_mock = scope.LinkedTypeSymbol->IsMock();
  auto const &type_scope = *scope.LinkedTypeSymbol->ScopeDefinedIn;
  const auto type_id = scope.LinkedTypeSymbol->GnSelfId();

  // The class scope each block attached with it, so a block a
  // narrower twin detaches takes its own with it.
  auto attached_cls_scopes = Vec<Pair<Scope*, Scope*>>();

  // Iterate through all the super scopes and check if the
  // name matches.
  for (const auto sup_scope : sup_scopes) {
    // Perform a relaxed comparison between the two types
    // (allows for specializations to match bases).
    auto bindings = GenericSubst();
    const auto own_mock_block = is_mock and not genex::contains(sm.Tree().GnSupBlocks, sup_scope);
    const auto pattern_id = sup_scope->TypeIdOf(*AstName(sup_scope->AstNode));

    // Bind the block's generics whilst checking that the
    // types match. Constraint checking is disabled here. A
    // side that does not key matches nothing.
    if (not own_mock_block and (type_id == nullptr or pattern_id == nullptr or not SupPatternApplies(
      *scope.LinkedTypeSymbol, type_id, type_scope, pattern_id, *sup_scope, bindings, false))) { continue; }

    // Only the block's own generics are its bindings: its pattern can name others' parameters too ("sup [T]
    // Vec[T]" matched against "Vec[Box[U]]", "U" a parameter of the type's own scope). A generic type is what the
    // pattern binds instead, so keeps all. A block over a pack ("sup [..Items] Tup[Items]") is attached with its pack
    // unbound, whatever the match bound it to: the block stands for every element set at once.
    const auto sup_params = sup_blocks::GnParamsOf(*sup_scope);
    if (not scope.LinkedTypeSymbol->IsGn()) {
      bindings = sup_params != nullptr ? BindingsFor(bindings, *sup_params) : GenericSubst();
    }
    if (const auto params = sup_params; params != nullptr) {
      if (const auto pack = params->GetVariadicParam(); pack != nullptr) {
        const auto pid = pack->ParamId();
        std::erase_if(bindings.TypeParams, [pid](auto const &x) { return x.first == pid; });
        std::erase_if(bindings.CompParams, [pid](auto const &x) { return x.first == pid; });
      }
    }
    const auto scope_args_id = ArgsIdOfBindings(bindings, type_scope);

    // Create a generic version of the super scope if needed.
    auto new_sup_scope = static_cast<Scope*>(nullptr);
    auto new_cls_scope = static_cast<Scope*>(nullptr);
    auto sup_sym = static_cast<TypeSymbol*>(nullptr);

    if ((scope_args_id != nullptr
        or (DoesSupHeadNameAPack(*sup_scope) and not AstName(sup_scope->AstNode)->IsCompilerGeneratedType()))
      and not genex::contains(sm.Tree().GnSupBlocks, sup_scope)) {
      // Build the generic sup scope for this instantiation,
      // and get the new cls symbol.
      tie(new_sup_scope, new_cls_scope) = MakeSupInstance(
        *sup_scope, scope, scope_args_id, &sm, meta);
      sup_sym = new_cls_scope ? new_cls_scope->LinkedTypeSymbol.get() : nullptr;

      // The constraint is checked here, against the constrained
      // type's super scopes - attached first if they are not yet -
      // and so is a comp parameter's, with what the match bound.
      if (auto _ = GenericSubst(); not SupPatternApplies(
        *scope.LinkedTypeSymbol, type_id, type_scope, pattern_id, *new_sup_scope, _, true)) { continue; }
      if (not SupMeetsCompConstraints(*sup_scope, bindings, type_scope, sm, meta)) { continue; }
    }
    else {
      const auto sup_proto = AstAs<SupPrototypeExtensionAst>(
        sup_scope->AstNode);
      new_sup_scope = sup_scope;
      const auto sup_cls_sym = sup_proto
        ? sup_scope->FindTypeSymbol(sup_proto->SuperCls.get())
        : nullptr;
      new_cls_scope = sup_cls_sym ? sup_cls_sym->LinkedScope : nullptr;
      sup_sym = new_cls_scope ? new_cls_scope->LinkedTypeSymbol.get() : nullptr;

      // Nothing bound, so there is no substitution to record -
      // but a constraint declared here still has to be checked.
      // A variadic parameter is what reaches this: it stands
      // for a list of types, so the match binds it to nothing,
      // while "sup [..T: Copy] Tup[T]" still constrains every
      // element it swallowed.
      if (auto _ = GenericSubst(); SupConstrainsItsParams(*sup_scope) and type_id != nullptr and pattern_id != nullptr
        and not SupPatternApplies(*scope.LinkedTypeSymbol, type_id, type_scope, pattern_id, *new_sup_scope, _, true)) {
        continue;
      }
    }

    // Prevent cyclic inheritance and self extension.
    if (const auto ext_ast = AstAs<SupPrototypeExtensionAst>(sup_scope->AstNode);
      ext_ast != nullptr and not ext_ast->Name->IsCompilerGeneratedType()) {
      ext_ast->CheckExtensionHierarchy(*cls_sym, sup_sym, *sup_scope);
    }

    // Register the super scope against the current scope.
    BumpTypeStructureGeneration();
    scope.DirectSupScopes.emplace_back(new_sup_scope);

    // Register the super scope's class scope against the current
    // scope, if it is different. This "difference" check ensures
    // that "sup [T] T ext A" doesn't create a "sup A ext A" link.
    const auto cls_scope_attached = new_cls_scope and scope.LinkedTypeSymbol != new_cls_scope->LinkedTypeSymbol;
    if (cls_scope_attached) {
      BumpTypeStructureGeneration();
      scope.DirectSupScopes.emplace_back(new_cls_scope);
      attached_cls_scopes.emplace_back(new_sup_scope, new_cls_scope);
    }
  }

  // With every block attached, what more than one of them declares
  // is settled at once, whatever order they were attached in.
  if (not is_mock) { SettleMemberClashes(scope, attached_cls_scopes); }
}

auto spp::analyse::utils::sup_attachment::SweepSuperScopes(ScopeManager &sm, CompilerMetaData *meta) -> void {
  struct HookReset {
    ~HookReset() { Scope::OnSupScopesRead = nullptr; }
  } const _hook_reset;

  // The recursive analysis technique. This avoids the double
  // sweep of attach all (ignoring constraints), and then
  // check the deferred constraints and prune.
  // A read can come from the middle of any analysis (keying a type, a lookup inside a qualified name), and the attach
  // is not part of it: it starts from a clean context, not the reader's ("TypeAnalysisTypeScope" pointing elsewhere).
  Scope::OnSupScopesRead = [&sm, meta](Scope const &read) {
    if (read.SupsAttached or read.LinkedTypeSymbol == nullptr) { return; }
    const auto _meta_guard = asts::meta::MetaGuard(meta, true);
    meta->ResetContext();
    ignore = AttachSpecificSuperScopes(const_cast<Scope&>(read), sm, meta);
  };

  // Each generic type parameter's super scopes first, now that
  // every alias is resolved: they are what its constraints name.
  // Not walked by the sweep (the "TempScopes" are no part of the
  // tree), and not attached as a type's are. By index: reading a
  // constraint can make an instance, which can add temporaries.
  auto &temps = sm.Tree().TempScopes;
  for (auto i = 0uz; i < temps.size(); ++i) {
    auto &temp = *temps[i];
    if (temp.LinkedTypeSymbol != nullptr and temp.LinkedTypeSymbol->Kind == TypeKind::GnTypeParam) {
      AttachGnConstraintScopes(temp);
    }
  }

  // The sweep creates scopes as it runs - attaching a
  // constrained sup instantiates the substituted type - so
  // it repeats until a pass attaches nothing new.
  for (auto found_new = true; found_new;) {
    found_new = false;
    sm.RestartWalk();
    for (auto it = ScopeIterator(sm.CurrentScope); it != ScopeIterator(); ++it) {
      // A "$" mock's blocks make nothing and are not matched, and
      // almost no mock is ever read, so it waits until one is.
      auto &swept = **it;
      if (swept.LinkedTypeSymbol != nullptr and swept.LinkedTypeSymbol->IsMock() and not swept.SupsAttached) {
        swept.SupsDeferred = true;
        continue;
      }
      if (AttachSpecificSuperScopes(swept, sm, meta)) { found_new = true; }
    }
  }
  sm.RestartWalk();
}

auto spp::analyse::utils::sup_attachment::AttachSpecificSuperScopes(
  Scope &scope, ScopeManager const &sm, CompilerMetaData *meta) -> bool {
  // Handle type symbols, each once. Marked first, so a scope
  // reached again while its own attachment runs (a cycle) is
  // not attached twice.
  if (scope.LinkedTypeSymbol == nullptr or scope.SupsAttached) { return false; }
  if (scope.LinkedTypeSymbol->Kind == TypeKind::GnTypeParam) { return false; }
  scope.SupsAttached = true;
  scope.SupsDeferred = false;
  const auto non_generic_sym = TypeRef::ForKindCheck(scope).Template();

  // Get the sup blocks for the type if there are any. A copy, as
  // attaching registers each instantiated mock's blocks in this same
  // map, which moves its values as it grows. A pure generic block
  // ("sup [T] T") names no type, so it applies to every one of them
  // and has to be merged in.
  const auto it = sm.Tree().NormalSupBlocks.find(non_generic_sym);
  auto scopes = it != sm.Tree().NormalSupBlocks.end() ? it->second : Vec<Scope*>();
  scopes.append_range(sm.Tree().GnSupBlocks);
  AttachSpecificSuperScopesImpl(scope, scopes, sm, meta);

  // Merge the overloads that appear in different sup-blocks
  // into one (shared) $MockType.
  CoalesceMethodMock(scope, sm);
  return true;
}

auto spp::analyse::utils::sup_attachment::AttachAllSuperScopes(
  ScopeManager &sm, CompilerMetaData *meta) -> void {
  SweepSuperScopes(sm, meta);

  // What the sweep put off is attached on its first read, from
  // wherever that is. The stage's own manager and meta data are gone
  // by then, so it has its own, as the stage it belongs to.
  Scope::OnDeferredSupsRead = [tree = &sm.Tree()](Scope const &read) {
    auto attach_sm = ScopeManager::ForTree(*tree);
    auto attach_meta = CompilerMetaData();
    attach_meta.CurrentStage = asts::meta::CompilerStage::kAttachSupScopes;
    ignore = AttachSpecificSuperScopes(const_cast<Scope&>(read), attach_sm, &attach_meta);
  };
}

auto spp::analyse::utils::sup_attachment::StopAttachingDeferredSups() -> void {
  Scope::OnDeferredSupsRead = nullptr;
}

auto spp::analyse::utils::sup_attachment::ClearSupStatementsCache() -> void {
  SupStatementsCache().clear();
}
