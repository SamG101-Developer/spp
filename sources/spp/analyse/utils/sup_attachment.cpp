module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.sup_attachment;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_blocks;
import spp.asts.ast;
import spp.asts.cmp_statement_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.module_prototype_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.interner;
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
    /// The narrowest of a set of members ("OrderOf"), and a pair
    /// that clashes, for an error to name: neither the narrower when
    /// there is no narrowest, or each within the other where only a
    /// call could choose.
    struct MemberOrder {
      Opt<std::size_t> Narrowest;
      Opt<Pair<std::size_t, std::size_t>> Clash;
    };
  }

  /// Whether "a" is written before "b": by module path, then position. A choice made in this order (which block an
  /// error blames) is the same in any module order.
  static auto WrittenBefore(
    Scope const *a, Scope const *b)
    -> bool;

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

  /// A "$" method mock's super scopes: its own blocks with their
  /// "FunXxx" class scopes, then those of every other block over
  /// its owner that holds a method of the same name, so one mock
  /// carries every overload.
  static auto CoalesceMethodMock(
    Scope &scope, ScopeManager const &sm) -> void;

  /// Whether a block's comp parameters meet their constraints with
  /// what the match bound them to ("bindings"), read where the
  /// matched type is ("read_in"): a block whose constraint the type
  /// fails does not attach, as one whose type constraint it fails
  /// does not. On a type naming an enclosing generic's parameters,
  /// met only where their constraints imply it.
  static auto SupMeetsCompConstraints(
    Scope const &sup_scope, GenericSubst const &bindings, Scope const &read_in,
    ScopeManager const &sm, CompilerMetaData &meta) -> bool;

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

  /// Of "count" members of one name (or super class, or signature)
  /// reached through blocks at one level, the one "within" every
  /// other and with none within it: the narrowest, which the
  /// instance takes ("MemberOrder"). With "call_bound" (a block
  /// with a parameter only a call binds, "CallBoundParamsOf"), the
  /// members are one only once a call binds it, so the call picks
  /// among them: none is the instance's, and only two each within
  /// the other clash (no call could choose).
  static auto OrderOf(
    std::size_t count, FuncRef<bool(std::size_t, std::size_t)> within, bool call_bound) -> MemberOrder;

  /// Whether "type" names one of "block"'s call-bound parameters: a
  /// type made inside the block itself ("Box[n + m]" in "sup [cmp n,
  /// cmp m] Box[n] ext Add[Box[m], Box[n + m]]"). The block does not
  /// attach to it: that would bind its head to "n + m", whose super
  /// class names "Box[n + m + m]", without end (E109). Only a call
  /// gives the parameter a value, and the type it makes is attached.
  static auto NamesOwnCallBoundParam(
    TypeId type, Scope const &block) -> bool;

  /// "OrderOf" for a group of blocks: block "i" within block "j"
  /// ("sup_blocks::IsWithin"), call-bound if any block is.
  static auto OrderBlocks(
    Vec<Scope*> const &group) -> MemberOrder;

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
    Scope &scope) -> void;

  /// "SettleMemberClashes" for "ext" blocks of one super class:
  /// the others are detached. Supers are one where they are the
  /// same but for call-bound parameters, which match each other.
  static auto SettleExtClashes(
    Scope &scope, Vec<Scope*> const &blocks) -> void;

  /// "SettleMemberClashes" for "type" and "cmp" statements of one
  /// name: the narrowest's block goes before the others'.
  static auto SettleStatementClashes(
    Scope &scope, Vec<Scope*> const &blocks) -> void;

  /// "SettleMemberClashes" for methods of one signature: they stay,
  /// for each call to choose; with no narrowest, E23.
  static auto SettleMethodClashes(
    Scope &scope, Vec<Scope*> const &blocks) -> void;

  /// Take "block" out of "sups" with the class scope attached with
  /// it, which is the entry after it when that is no block: each
  /// block is attached followed by its class scope, if it has one.
  /// By position: two blocks extending one class are each followed
  /// by the same scope, and the other block's copy stays.
  static auto TakeWithClsScope(
    Vec<Scope*> &sups, Scope &block) -> Vec<Scope*>;

  /// Move "block", with the class scope attached with it, to just
  /// before "before" in "scope"'s direct sup scopes.
  static auto MoveSupScopeBefore(
    Scope &scope, Scope &block, Scope const &before) -> void;

  /// Take "block" off "scope"'s direct sup scopes, with the class
  /// scope attached with it: a narrower twin replaces it.
  static auto DetachSupScope(
    Scope &scope, Scope &block) -> void;

  /// What a block's match bound, kept to the block's own generics: its pattern can name others' parameters too
  /// ("sup [T] Vec[T]" matched against "Vec[Box[U]]", "U" a parameter of the type's own scope). A block over a pack
  /// ("sup [..Items] Tup[Items]") is attached with its pack unbound, whatever the match bound it to: the block stands
  /// for every element set at once.
  static auto OwnBindings(
    Scope const &block, GenericSubst const &bindings) -> GenericSubst;

  /// Attach a block to the type it is matched against, if it applies to it.
  static auto MatchBlock(
    BlockMatch &match, ScopeManager const &sm, CompilerMetaData &meta) -> bool;

  /// "MatchBlock", keeping one refused by what it read half matched, to be
  /// matched again ("Matching::Refused").
  static auto MatchBlockOrWait(
    BlockMatch match, ScopeManager const &sm, CompilerMetaData &meta) -> bool;

  /// Match those kept again, until none of what they read has changed.
  static auto MatchRefusedAgain(
    ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Work out a block's header. The value it names is run apart from what is
  /// being matched now, so the types it needs settle for themselves; what they
  /// could not answer yet is left to be matched again here.
  static auto AskHeaderApart(
    Scope const &block, ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Work out the headers of the blocks left until last, and match them. While
  /// a header's value is run, only a "$" mock's: the others are asked for by name.
  static auto MatchWaiting(
    ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Match those waiting whose header is worked out now.
  static auto MatchReady(
    ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Whether "block" would give the type it is over a member "name": its own, or
  /// its super class's, which is known without the value it is given.
  static auto GivesMember(
    Scope const &block, IdentifierAst const &name) -> bool;

  /// Attach every type's super scopes but the "$" mocks', checking
  /// each generic constraint as it is attached. A constraint is
  /// checked against the constrained type's own super scopes, which
  /// critically may not be attached yet - so while this runs,
  /// reading a scope's super scopes attaches them first.
  static auto SweepSuperScopes(ScopeManager &sm, CompilerMetaData &meta) -> void;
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

auto spp::analyse::utils::sup_attachment::CoalesceMethodMock(
  Scope &scope, ScopeManager const &sm) -> void {
  // Sanity guard on symbol type; we only want to hit $MockTypes
  // here, and do an ast check too.
  if (scope.LinkedTypeSymbol == nullptr or scope.LinkedTypeSymbol->Kind != TypeKind::FnMock
    or scope.Parent == nullptr) { return; }
  const auto sup_node = scope.Parent->AstNode;
  if (not sup_blocks::IsSupBlock(FromPtr(sup_node))) { return; }

  // The owner's other sup-blocks. A block of an instantiation ("Box[S32]") has its own mock, so its siblings are the
  // instantiation's blocks, whose mocks are typed in its terms; a template's are the blocks registered for the type
  // being superimposed over. There might be none, in which case, return early too.
  auto owner_blocks = Vec<Scope*>();
  auto const *const self_sym = scope.Parent->FindSelfSymbol(true);
  auto *const owner_scope = self_sym != nullptr ? self_sym->LinkedScope : nullptr;
  if (owner_scope != nullptr and owner_scope->LinkedTypeSymbol != nullptr
    and owner_scope->LinkedTypeSymbol->InstanceOf != nullptr) {
    for (auto *const block : owner_scope->GetDirectSupScopes()) {
      if (sup_blocks::IsSupBlock(FromPtr(block->AstNode))) { owner_blocks.emplace_back(block); }
    }
  }
  else if (auto const *const owner_sym = sup_blocks::OwnerSymOf(*scope.Parent); owner_sym != nullptr) {
    owner_blocks = sm.Tree().SupBlocksOf(*owner_sym);
  }
  if (owner_blocks.empty()) { return; }

  // Get the mock name, like $MockType for "fun mock_type()"
  // overloads, and begin iterating the matching sup blocks.
  const auto mock_name = scope.LinkedTypeSymbol->Name->WithoutGns();
  for (const auto block : owner_blocks) {
    if (block == scope.Parent) { continue; }
    const auto sibling = block->FindTypeSymbol(FromPtr(mock_name.get()), true, false);
    if (sibling == nullptr or sibling == scope.LinkedTypeSymbol.get()) { continue; }
    for (auto *ext_scope : sm.Tree().SupBlocksOf(*sibling)) {
      const auto ext = AstAs<SupPrototypeExtensionAst>(ext_scope->AstNode);
      if (ext == nullptr or genex::contains(scope.DirectSupScopesAsIs(), ext_scope)) { continue; }
      scope.EditSups([&](Vec<Scope*> &sups) {
        sups.emplace_back(ext_scope);
        if (auto *const fn_scope = sup_blocks::SuperClsScopeOf(*ext_scope);
          fn_scope != nullptr and not genex::contains(sups, fn_scope)) {
          sups.emplace_back(fn_scope);
        }
      });
    }
  }
}

auto spp::analyse::utils::sup_attachment::SupMeetsCompConstraints(
  Scope const &sup_scope, GenericSubst const &bindings, Scope const &read_in,
  ScopeManager const &sm, CompilerMetaData &meta) -> bool {
  auto const *const params = sup_blocks::GnParamsOf(sup_scope);
  if (params == nullptr) { return true; }

  // A parameter only a call binds (an "ext" block's "that_w" in "From[F[that_w]]", "CallBoundParamsOf") has its
  // atoms checked where the call infers it, and the block attaches whatever they say.
  const auto left_to_use = sup_blocks::CallBoundParamsOf(sup_scope);
  for (auto const *const param : params->GetCompParams()) {
    if (param->GetCompConstraints().empty()) { continue; }
    auto tm = sm.NewManagerAt(FromPtr(const_cast<Scope*>(&read_in)));
    const auto _meta_guard = asts::meta::MetaGuard(meta);
    if (comp_constraints::FindUnmetCompConstraint(*param, sup_scope, bindings, tm, meta, left_to_use).has_value()) {
      return false;
    }
  }
  return true;
}

auto spp::analyse::utils::sup_attachment::AttachGnConstraintScopes(
  Scope &dummy_scope) -> void {
  auto const &sym = *dummy_scope.LinkedTypeSymbol;
  // Cleared first: resolving a constraint can instantiate, and nothing then reads the parameter's old constraints.
  dummy_scope.EditSups([](Vec<Scope*> &sups) { sups.clear(); });
  for (auto const &constraint : sym.TypeConstraints) {
    auto const *const named = TypeRef::Of(*constraint, *sym.ScopeDefinedIn).Symbol;
    if (named != nullptr and named->LinkedScope != nullptr) {
      dummy_scope.EditSups([&](Vec<Scope*> &sups) { sups.emplace_back(named->LinkedScope); });
    }
  }
}

auto spp::analyse::utils::sup_attachment::OrderOf(
  const std::size_t count, FuncRef<bool(std::size_t, std::size_t)> within, const bool call_bound) -> MemberOrder {
  // Only two each within the other clash, and none is the instance's.
  auto order = MemberOrder();
  if (call_bound) {
    for (auto i = 0uz; i < count and not order.Clash.has_value(); ++i) {
      for (auto j = i + 1; j < count and not order.Clash.has_value(); ++j) {
        if (within(i, j) and within(j, i)) { order.Clash = {i, j}; }
      }
    }
    return order;
  }

  // The one within every other and with none within it.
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
  order.Clash = Pair<std::size_t, std::size_t>{0, count > 1 ? 1 : 0};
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

auto spp::analyse::utils::sup_attachment::NamesOwnCallBoundParam(
  const TypeId type, Scope const &block) -> bool {
  if (type == nullptr) { return false; }
  const auto call_bound = sup_blocks::CallBoundParamsOf(block);
  return not call_bound.empty()
    and scopes::ParamsNamedBy(type).Any([&](const std::uint64_t pid) { return genex::contains(call_bound, pid); });
}

auto spp::analyse::utils::sup_attachment::OrderBlocks(
  Vec<Scope*> const &group) -> MemberOrder {
  const auto within = [&group](const std::size_t i, const std::size_t j) {
    auto bindings = GenericSubst();
    return sup_blocks::IsWithin(*group[i], *group[j], bindings);
  };
  const auto call_bound = genex::any_of(
    group, [](Scope const *b) { return not sup_blocks::CallBoundParamsOf(*b).empty(); });
  return OrderOf(group.size(), within, call_bound);
}

auto spp::analyse::utils::sup_attachment::SettleMemberClashes(
  Scope &scope) -> void {
  // The blocks attached at this level, as written ("$" mocks' own are none of them), in the order they are written: the
  // order they were attached in follows the modules', which a clash's report and choice must not.
  const auto blocks_of = [&] {
    auto blocks = scope.DirectSupScopesAsIs()
      | genex::views::filter([](auto const *s) { return sup_blocks::IsWrittenSupBlock(FromPtr(s->AstNode)); })
      | genex::to<Vec>();
    // Todo: no test pins this order; the harness can't set module order (see
    // the red "..._blames_the_later_block_in_any_module_order").
    genex::actions::sort(blocks, WrittenBefore);
    return blocks;
  };
  SettleExtClashes(scope, blocks_of());
  const auto blocks = blocks_of();
  SettleStatementClashes(scope, blocks);
  SettleMethodClashes(scope, blocks);
}

auto spp::analyse::utils::sup_attachment::WrittenBefore(
  Scope const *a, Scope const *b) -> bool {
  const auto path_of = [](Scope const &block) {
    auto const *const mod = block.GetParentModule();
    auto const *const ast = mod != nullptr ? asts::AstAs<asts::ModulePrototypeAst>(mod->AstNode) : nullptr;
    return ast != nullptr ? ast->FilePath : Path();
  };
  const auto path_a = path_of(*a);
  const auto path_b = path_of(*b);
  return path_a != path_b ? path_a < path_b : a->AstNode->PosStart() < b->AstNode->PosStart();
}

auto spp::analyse::utils::sup_attachment::SettleExtClashes(
  Scope &scope, Vec<Scope*> const &blocks) -> void {
  // Blocks with a parameter only a call binds ("CallBoundParamsOf") are one member only once the call binds it. Their
  // supers are one where they are the same here but for those parameters, which match each other ("From[X[b]]" in two
  // blocks): they unify binding only those. Anything else still open (a template's own head parameters) is compared
  // by identity.
  const auto same_but_call_bound = [](TypeId given, Scope const &given_block, TypeId declared, Scope const &block) {
    auto bound = GenericSubst();
    if (not UnifyTypeIds(given, declared, given_block, block, bound, false, false)) { return false; }
    const auto free = sup_blocks::CallBoundParamsOf(block);
    return not bound.Any([&](const std::uint64_t pid, GnId) { return not genex::contains(free, pid); });
  };

  // Each group led by its first block's super class, keyed once.
  auto groups = Vec<Vec<Scope*>>();
  auto group_ids = Vec<TypeId>();
  for (auto *const block : blocks) {
    const auto super_id = sup_blocks::SuperClsIdOf(*block);
    if (super_id == nullptr) { continue; }
    auto g = 0uz;
    while (g < groups.size() and group_ids[g] != super_id
      and not same_but_call_bound(super_id, *block, group_ids[g], *groups[g][0])) { ++g; }
    if (g < groups.size()) { groups[g].emplace_back(block); }
    else {
      groups.emplace_back(Vec<Scope*>{block});
      group_ids.emplace_back(super_id);
    }
  }

  // The narrowest stays attached, the others are detached.
  const auto super_of = [](Scope const *block) -> TypeAst const& {
    return *AstAs<SupPrototypeExtensionAst>(block->AstNode)->SuperCls;
  };
  for (auto const &group : groups) {
    if (group.size() < 2) { continue; }
    const auto order = OrderBlocks(group);
    if (const auto clash = order.Clash; clash.has_value()) {
      Raise<errors::SppSuperimpositionDoubleExtensionError>(ERR_ARGS(
        super_of(group[clash->first]), super_of(group[clash->second])));
    }
    for (auto i = 0uz; order.Narrowest.has_value() and i < group.size(); ++i) {
      if (i != *order.Narrowest) { DetachSupScope(scope, *group[i]); }
    }
  }
}

auto spp::analyse::utils::sup_attachment::SettleStatementClashes(
  Scope &scope, Vec<Scope*> const &blocks) -> void {
  // Each "type" and "cmp" statement by kind and interned name, in the order first declared (a few per type: a list).
  struct Named {
    bool IsType;
    spp::utils::InternedId Id;
    Vec<Pair<Scope*, Ast const*>> Declared;
  };
  auto by_name = Vec<Named>();
  const auto declare = [&](const bool is_type, const spp::utils::InternedId id, Scope *block, Ast const *name) {
    const auto it = genex::find_if(by_name, [&](auto const &n) { return n.IsType == is_type and n.Id == id; });
    auto &named = it != by_name.end() ? *it : by_name.emplace_back(Named{is_type, id, {}});
    named.Declared.emplace_back(block, name);
  };
  for (auto *const block : blocks) {
    for (const auto member : AstBody(FromPtr(block->AstNode))) {
      if (auto const *const type_stmt = member->To<TypeStatementAst>(); type_stmt != nullptr) {
        declare(true, type_stmt->NewType->NameId(), block, type_stmt->NewType.get());
      }
      else if (auto const *const cmp_stmt = member->To<CmpStatementAst>();
        cmp_stmt != nullptr and not cmp_stmt->Type.Get()->IsCompilerGeneratedType()) {
        declare(false, cmp_stmt->Name->NameId(), block, cmp_stmt->Name.get());
      }
    }
  }

  // The narrowest's block goes before the others', which it shadows. Among blocks a call binds, the call picks, as
  // for an "ext" or a method: only two each within the other clash.
  for (auto const &[is_type, _, declared] : by_name) {
    if (declared.size() < 2) { continue; }
    const auto group = declared | genex::views::transform([](auto const &d) { return d.first; }) | genex::to<Vec>();
    const auto order = OrderBlocks(group);
    if (const auto clash = order.Clash; clash.has_value()) {
      Raise<errors::SppIdentifierDuplicateError>(ERR_ARGS(
        *declared[clash->first].second, *declared[clash->second].second,
        is_type ? "associated type" : "comptime constant"));
    }
    for (auto i = 0uz; order.Narrowest.has_value() and i < group.size(); ++i) {
      if (i != *order.Narrowest) { MoveSupScopeBefore(scope, *group[*order.Narrowest], *group[i]); }
    }
  }
}

auto spp::analyse::utils::sup_attachment::SettleMethodClashes(
  Scope &scope, Vec<Scope*> const &blocks) -> void {
  // Each method name, with the blocks declaring it.
  auto method_names = Map<spp::utils::InternedId, Pair<Shared<IdentifierAst>, Vec<Scope const*>>>();
  for (auto const *const block : blocks) {
    for (auto *const sup_ast : AstBody(FromPtr(block->AstNode)) | genex::views::cast_dynamic<SupPrototypeExtensionAst*>) {
      auto const *const proto = AstBody(FromPtr(sup_ast))[0]->To<FunctionPrototypeAst>();
      if (proto == nullptr) { continue; }
      auto &[name, declaring] = method_names[proto->Name->NameId()];
      if (name == nullptr) { name = proto->Name; }
      if (not genex::contains(declaring, block)) { declaring.emplace_back(block); }
    }
  }

  // The narrowest is chosen at each call; with none, no call could choose (E23).
  for (auto const &[_, named] : method_names) {
    auto const &[name, declaring] = named;
    if (declaring.size() < 2) { continue; }
    // Each declaring block's own: blocks at one level hide none of each other's ("MethodsOf"'s overrides are of a
    // nearer block over a further one).
    auto entries = Vec<overload_resolution::MethodEntry>();
    for (auto const *const block : declaring) {
      entries.append_range(overload_resolution::MethodsDeclaredIn(*block, *name));
    }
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
      const auto call_bound = genex::any_of(
        clash, [](auto const &e) { return not sup_blocks::CallBoundParamsOf(*e.ReachedThrough).empty(); });
      if (const auto pair = OrderOf(clash.size(), within, call_bound).Clash; pair.has_value()) {
        Raise<errors::SppFunctionPrototypeConflictError>(
          ERR_ARGS(*clash[pair->first].Proto, *clash[pair->second].Proto));
      }
    }
  }
}

auto spp::analyse::utils::sup_attachment::TakeWithClsScope(
  Vec<Scope*> &sups, Scope &block) -> Vec<Scope*> {
  const auto at = std::find(sups.begin(), sups.end(), &block);
  if (at == sups.end()) { return {}; }
  const auto with_cls = at + 1 != sups.end() and not sup_blocks::IsSupBlock(FromPtr((*(at + 1))->AstNode));
  const auto end = at + (with_cls ? 2 : 1);
  auto out = Vec<Scope*>(at, end);
  sups.erase(at, end);
  return out;
}

auto spp::analyse::utils::sup_attachment::MoveSupScopeBefore(
  Scope &scope, Scope &block, Scope const &before) -> void {
  const auto at = [](Vec<Scope*> const &sups, Scope const *s) {
    return std::find(sups.begin(), sups.end(), s) - sups.begin();
  };
  if (at(scope.DirectSupScopesAsIs(), &block) < at(scope.DirectSupScopesAsIs(), &before)) { return; }
  scope.EditSups([&](Vec<Scope*> &sups) {
    const auto moved = TakeWithClsScope(sups, block);
    sups.insert(sups.begin() + at(sups, &before), moved.begin(), moved.end());
  });
}

auto spp::analyse::utils::sup_attachment::DetachSupScope(
  Scope &scope, Scope &block) -> void {
  scope.EditSups([&](Vec<Scope*> &sups) {
    ignore = TakeWithClsScope(sups, block);
  });
}

auto spp::analyse::utils::sup_attachment::OwnBindings(
  Scope const &block, GenericSubst const &bindings) -> GenericSubst {
  auto const *const params = sup_blocks::GnParamsOf(block);
  if (params == nullptr) { return {}; }
  auto out = BindingsFor(bindings, *params);
  if (auto const *const pack = params->GetVariadicParam(); pack != nullptr) { out.Erase(pack->ParamId()); }
  return out;
}

auto spp::analyse::utils::sup_attachment::MatchBlock(
  BlockMatch &match, ScopeManager const &sm, CompilerMetaData &meta) -> bool {
  using utils::monomorphization::MakeSupInstance;

  // Matched as a pattern: a template as itself over its own
  // parameters ("GnSelfId"). For example, from Vec, get
  // Vec[T=T].
  auto &scope = *match.Over;
  auto *const sup_scope = match.Block;
  const auto is_mock = scope.LinkedTypeSymbol->IsMock();
  auto const &type_scope = *scope.LinkedTypeSymbol->ScopeDefinedIn;
  const auto type_id = scope.LinkedTypeSymbol->GnSelfId();

  // Perform a relaxed comparison between the two types
  // (allows for specializations to match bases).
  auto bindings = GenericSubst();
  const auto is_blanket = genex::contains(sm.Tree().GnSupBlocks, sup_scope);
  const auto own_mock_block = is_mock and not is_blanket;
  const auto pattern_id = sup_scope->HeadTypeId();
  if (NamesOwnCallBoundParam(type_id, *sup_scope)) { return false; }

  // Bind the block's generics whilst checking that the
  // types match. Constraint checking is disabled here. A
  // side that does not key matches nothing.
  if (not own_mock_block and (type_id == nullptr or pattern_id == nullptr or not UnifyTypeIds(
    type_id, pattern_id, type_scope, *sup_scope, bindings, false, false))) { return false; }

  bindings = OwnBindings(*sup_scope, bindings);
  const auto scope_args_id = ArgsIdOfBindings(bindings, type_scope);

  // An instance of the block where its match bound its generics (or it is over a pack), else the block as written.
  const auto over_a_pack = DoesSupHeadNameAPack(*sup_scope) and sup_blocks::IsWrittenSupBlock(FromPtr(sup_scope->AstNode));
  const auto made = not is_blanket and (scope_args_id != nullptr or over_a_pack);

  // A comp parameter's constraints read the template and what the match bound, so are checked before anything is
  // made: an instance failing them would be left in the tree.
  if (made and not SupMeetsCompConstraints(*sup_scope, bindings, type_scope, sm, meta)) { return false; }
  if (match.Made == nullptr) {
    tie(match.Made, match.MadeSuper) = made
      ? MakeSupInstance(*sup_scope, scope, scope_args_id, sm, meta)
      : Tup<Scope*, Scope*>{sup_scope, sup_blocks::SuperClsScopeOf(*sup_scope)};
  }
  auto *const new_sup_scope = match.Made;
  auto *const new_cls_scope = match.MadeSuper;

  // The type constraints, against the constrained type's super scopes (attached first if they are not yet), read in
  // the instance, where every parameter is bound (read on the template, one naming a parameter bound later in the
  // match would be read unbound: feature-freeze-bug-hunt 37). A block as written has nothing bound, but a constraint
  // declared there is still checked: a variadic parameter is what reaches it, which the match binds to nothing,
  // while "sup [..T: Copy] Tup[T]" constrains every element it swallowed. An instance is only made from a match, so
  // both ids are there.
  if (auto _ = GenericSubst(); (made or SupConstrainsItsParams(*sup_scope)) and type_id != nullptr
    and pattern_id != nullptr and not UnifyTypeIds(type_id, pattern_id, type_scope, *new_sup_scope, _)) {
    return false;
  }

  // Prevent cyclic inheritance and self extension.
  if (const auto ext_ast = AstAs<SupPrototypeExtensionAst>(sup_scope->AstNode);
    ext_ast != nullptr and not ext_ast->Name->IsCompilerGeneratedType()) {
    ext_ast->CheckExtensionHierarchy(FromPtr(new_cls_scope), *sup_scope);
  }

  // Register the super scope against the current scope, then
  // its class scope, if it is different. This "difference" check
  // ensures that "sup [T] T ext A" doesn't create a "sup A ext A"
  // link. One structure change, as nothing reads between them.
  const auto cls_scope_attached = new_cls_scope and scope.LinkedTypeSymbol != new_cls_scope->LinkedTypeSymbol;
  scope.EditSups([&](Vec<Scope*> &sups) {
    sups.emplace_back(new_sup_scope);
    if (cls_scope_attached) { sups.emplace_back(new_cls_scope); }
  });
  return true;
}

auto spp::analyse::utils::sup_attachment::MatchBlockOrWait(
  BlockMatch match, ScopeManager const &sm, CompilerMetaData &meta) -> bool {
  // What it reads is what is noted while it is matched. A type attached on the
  // way has its own blocks' reads kept with them.
  auto &matching = sm.Tree().SupMatching;
  if (not sup_blocks::HeaderPartOf(*match.Block).IsDone()) {
    matching.Waiting.emplace_back(std::move(match));
    return false;
  }
  const auto before = matching.Read.size();
  const auto attached = MatchBlock(match, sm, meta);
  const auto read = matching.Read.begin() + static_cast<std::ptrdiff_t>(before);
  if (not attached and read != matching.Read.end()) {
    match.Read.assign(read, matching.Read.end());
    matching.Refused.emplace_back(std::move(match));
  }
  matching.Read.erase(read, matching.Read.end());
  return attached;
}

auto spp::analyse::utils::sup_attachment::MatchRefusedAgain(
  ScopeManager const &sm, CompilerMetaData &meta) -> void {
  // By index: matching one can attach other types, which keeps more. One
  // refused again is kept again, with what it read this time.
  auto &refused = sm.Tree().SupMatching.Refused;
  const auto changed = [](HalfRead const &read) { return read.Of->SupsVersion() != read.Version; };
  for (auto again = true; again;) {
    again = false;
    for (auto i = 0uz; i < refused.size(); ++i) {
      if (not genex::any_of(refused[i].Read, changed)) { continue; }
      auto match = std::exchange(refused[i], {});
      auto &over = *match.Over;
      if (not MatchBlockOrWait(std::move(match), sm, meta)) { continue; }
      if (not over.LinkedTypeSymbol->IsMock()) { SettleMemberClashes(over); }
      again = true;
    }
  }
}

auto spp::analyse::utils::sup_attachment::AskHeaderApart(
  Scope const &block, ScopeManager const &sm, CompilerMetaData &meta) -> void {
  auto &matching = sm.Tree().SupMatching;
  struct Guard {
    Matching &Now;
    Matching Before;
    ~Guard() {
      Before.Refused.append_range(Now.Refused | genex::views::move);
      Before.Waiting = std::move(Now.Waiting);
      Now = std::move(Before);
    }
  };
  const auto guard = Guard{matching, std::exchange(matching, {})};
  matching.Waiting = guard.Before.Waiting;
  matching.IsApart = true;
  sup_blocks::AskHeader(block, sm, meta);
}

auto spp::analyse::utils::sup_attachment::MatchReady(
  ScopeManager const &sm, CompilerMetaData &meta) -> void {
  auto &waiting = sm.Tree().SupMatching.Waiting;
  const auto is_ready = [](BlockMatch const &m) { return sup_blocks::HeaderPartOf(*m.Block).IsDone(); };
  for (auto it = genex::find_if(waiting, is_ready); it != waiting.end(); it = genex::find_if(waiting, is_ready)) {
    auto match = std::move(*it);
    waiting.erase(it);
    auto &over = *match.Over;
    if (MatchBlockOrWait(std::move(match), sm, meta) and not over.LinkedTypeSymbol->IsMock()) { SettleMemberClashes(over); }
  }
  MatchRefusedAgain(sm, meta);
}

auto spp::analyse::utils::sup_attachment::MatchWaiting(
  ScopeManager const &sm, CompilerMetaData &meta) -> void {
  auto &matching = sm.Tree().SupMatching;
  if (matching.Waiting.empty()) { return; }
  MatchReady(sm, meta);
  const auto can_ask = [&](BlockMatch const &m) {
    return not sup_blocks::HeaderPartOf(*m.Block).IsRunning()
      and (not matching.IsApart or m.Over->LinkedTypeSymbol->IsMock());
  };
  while (true) {
    const auto next = genex::find_if(matching.Waiting, can_ask);
    if (next == matching.Waiting.end()) { return; }
    AskHeaderApart(*next->Block, sm, meta);
    MatchReady(sm, meta);
  }
}

auto spp::analyse::utils::sup_attachment::GivesMember(
  Scope const &block, IdentifierAst const &name) -> bool {
  if (block.HasVarSymbol(name, true)) { return true; }
  auto const *const ext = AstAs<SupPrototypeExtensionAst>(block.AstNode);
  auto const *const super = ext != nullptr ? block.FindHeadSymbol(*ext->SuperCls) : nullptr;
  return super != nullptr and super->LinkedScope != nullptr
    and not member_lookup::ScopesDeclaringVar(*super->LinkedScope, name).empty();
}

auto spp::analyse::utils::sup_attachment::AskWaitingFor(
  Scope const &scope, IdentifierAst const &name, ScopeManager const &sm, CompilerMetaData &meta) -> void {
  auto &matching = sm.Tree().SupMatching;
  if (matching.Waiting.empty()) { return; }
  const auto gives = [&](BlockMatch const &m) {
    return (m.Over == &scope or genex::contains(scope.GetSupScopes(), m.Over)) and GivesMember(*m.Block, name);
  };
  while (true) {
    const auto next = genex::find_if(matching.Waiting, gives);
    if (next == matching.Waiting.end()) { return; }
    AskHeaderApart(*next->Block, sm, meta);
    MatchReady(sm, meta);
  }
}

auto spp::analyse::utils::sup_attachment::SweepSuperScopes(ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Attached on first read, from now until the tree goes: a scope whose super scopes are read mid-sweep is attached
  // then (one being matched already is noted, "Matching"), and what the sweep leaves is attached when it is read. A
  // read can come from the middle of any analysis (keying a type, a lookup inside a qualified name), and the attach is
  // not part of it: it has a manager and a clean context of its own, as the stage it belongs to.
  // A scope that can never attach (no type symbol: a block, function or module scope; a generic parameter) is asked
  // here on every read, so it answers before any manager or context is made: "AttachSpecificSuperScopes"' own guard.
  Scope::OnSupScopesRead = [tree = &sm.Tree()](Scope const &read) {
    auto const *const sym = read.LinkedTypeSymbol.get();
    if (sym == nullptr or sym->Kind == TypeKind::GnTypeParam) { return; }
    if (read.Sups == Scope::SupsState::kPending) {
      auto attach_sm = ScopeManager(*tree);
      auto attach_meta = CompilerMetaData();
      attach_meta.CurrentStage = asts::meta::CompilerStage::kAttachSupScopes;
      ignore = AttachSpecificSuperScopes(const_cast<Scope&>(read), attach_sm, attach_meta);
    }
    if (read.Sups == Scope::SupsState::kMatching) {
      tree->SupMatching.Read.emplace_back(HalfRead{&read, read.SupsVersion()});
    }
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
  // it repeats until a pass attaches nothing new. By index, for
  // the same reason.
  auto found_new = false;
  const auto sweep = [&](auto const &self, Scope &swept) -> void {
    // A "$" mock's blocks make nothing and are not matched, and
    // almost no mock is ever read, so it waits until one is.
    auto const *const sym = swept.LinkedTypeSymbol.get();
    if (sym == nullptr or not sym->IsMock()) { found_new |= AttachSpecificSuperScopes(swept, sm, meta); }
    for (auto i = 0uz; i < swept.Children.size(); ++i) { self(self, *swept.Children[i]); }
  };
  do {
    found_new = false;
    sweep(sweep, *sm.GlobalScope());

    // A header no type was matched against, for its errors.
    auto blocks = sm.Tree().GnSupBlocks;
    for (auto const &[_, over] : sm.Tree().NormalSupBlocks) { blocks.append_range(over); }
    for (auto const *const scope : blocks) {
      if (not sup_blocks::IsWrittenSupBlock(FromPtr(scope->AstNode)) or sup_blocks::HeaderPartOf(*scope).IsDone()) { continue; }
      AskHeaderApart(*scope, sm, meta);
      MatchWaiting(sm, meta);
      found_new = true;
    }
  } while (found_new);
}

auto spp::analyse::utils::sup_attachment::AttachSpecificSuperScopes(
  Scope &scope, ScopeManager const &sm, CompilerMetaData &meta) -> bool {
  // Handle type symbols, each once. Marked first, so a scope
  // reached again while its own attachment runs (a cycle) is
  // not attached twice.
  auto const *const sym = scope.LinkedTypeSymbol.get();
  if (sym == nullptr or scope.Sups != Scope::SupsState::kPending or sym->Kind == TypeKind::GnTypeParam) { return false; }

  // Settled with the first of those being matched, or if an error leaves it.
  auto &matching = sm.Tree().SupMatching;
  struct Guard {
    Matching &All;
    bool IsFirst;
    ~Guard() {
      if (not IsFirst) { return; }
      for (auto *const s : All.Open) { s->Sups = Scope::SupsState::kSettled; }
      All.Open.clear();
      All.Read.clear();
      if (not All.IsApart) { All.Refused.clear(); }
    }
  };
  const auto guard = Guard{matching, matching.Open.empty()};
  scope.Sups = Scope::SupsState::kMatching;
  matching.Open.emplace_back(&scope);
  const auto non_generic_sym = TypeRef::ForKindCheck(scope).Template();

  // Get the sup blocks for the type if there are any. A copy, as
  // attaching registers each instantiated mock's blocks in this same
  // map, which moves its values as it grows. A pure generic block
  // ("sup [T] T") names no type, so it applies to every one of them
  // and has to be merged in.
  auto scopes = sm.Tree().SupBlocksOf(*non_generic_sym);
  scopes.append_range(sm.Tree().GnSupBlocks);
  scope.EditSups([](Vec<Scope*> &sups) { sups.clear(); });
  for (auto *const block : scopes) { ignore = MatchBlockOrWait({.Over = &scope, .Block = block}, sm, meta); }

  // With every block attached, what more than one of them declares
  // is settled at once, whatever order they were attached in.
  if (not scopes.empty() and not sym->IsMock()) { SettleMemberClashes(scope); }

  // Merge the overloads that appear in different sup-blocks
  // into one (shared) $MockType.
  CoalesceMethodMock(scope, sm);
  if (guard.IsFirst) {
    MatchRefusedAgain(sm, meta);
    MatchWaiting(sm, meta);
  }
  return true;
}

auto spp::analyse::utils::sup_attachment::AttachAllSuperScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  SweepSuperScopes(sm, meta);
}

auto spp::analyse::utils::sup_attachment::StopAttachingOnRead() -> void {
  Scope::OnSupScopesRead = nullptr;
}
