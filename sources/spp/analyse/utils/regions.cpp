module;
#include <spp/macros.hpp>

module spp.analyse.utils.regions;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_members;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_early_return_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_index_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.interner;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, IsRuntimeMemberAccess);
use_alias(spp::asts, IsStaticMemberAccess);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorEarlyReturnAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorIndexAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::regions {
  /// A place written out as its root's name and its steps ("a.b.c"). Runs
  /// through the steps after the root.
  static auto PlaceText(Place const &place) -> Str;
}

SPP_MOD_BEGIN
spp::analyse::utils::regions::PlaceAt::PlaceAt() = default;

spp::analyse::utils::regions::PlaceAt::PlaceAt(
  const asts::Site site, Opt<Place> of) :
  Site(site), Of(std::move(of)) {
}

spp::analyse::utils::regions::PlaceAt::PlaceAt(
  PlaceAt const &) = default;

spp::analyse::utils::regions::PlaceAt::PlaceAt(
  PlaceAt &&) noexcept = default;

auto spp::analyse::utils::regions::PlaceAt::operator=(
  PlaceAt const &) -> PlaceAt& = default;

auto spp::analyse::utils::regions::PlaceAt::operator=(
  PlaceAt &&) noexcept -> PlaceAt& = default;

spp::analyse::utils::regions::PlaceAt::~PlaceAt() = default;
SPP_MOD_END

/// [CHECKED]
auto spp::analyse::utils::regions::PlaceText(Place const &place) -> Str {
  // The output string starts as the name on the root variable symbol. For each
  // part, un-intern the step part and append to the output string.
  auto out = place.Root != nullptr ? place.Root->Name->Val : Str();
  for (auto const &step : place.Steps) {
    auto step_text = Str(spp::utils::InternedText(step.Name));
    out += "." + step_text + (step.Opaque ? "()" : "");
  }
  return out;
}

auto spp::analyse::utils::regions::PlaceOf(
  Ast const &ast, Scope const &scope, CompilerMetaData const &meta) -> Opt<Place> {
  // Walk in from the outermost step. An attribute or a method called on a place
  // is a step; a dereference is none. A call of anything else (a function, a
  // value) hands back a temporary, which is no place.
  auto steps = Vec<PlaceStep>();
  auto cur = asts::Unparenthesised(ast);
  for (; cur->To<PostfixExpressionAst>() != nullptr; cur = asts::Unparenthesised(*cur)) {
    const auto postfix = cur->To<PostfixExpressionAst>();

    // What a "GenOnce" yields is a place reached through its frame, named by
    // the frame: the frame holds the call's borrows, and this reaches into them
    // ("Reached"), as a resume of a named generator does.
    if (auto const *const frame = postfix->Op->OnceFrame(meta); frame != nullptr) {
      steps.push_back(ResStep());
      cur = frame;
      break;
    }
    // For a runtime member access, get the interned id of the member being
    // accessed, and add it to the steps.
    const auto member = postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>();
    if (member != nullptr) {
      steps.push_back({.Name = member->Name->NameId()});
      cur = postfix->Lhs.get();
    }

    // Break at a static member access, because we are no longer looking at a
    // place. Move into the left part of a deref operation. Todo: Does this
    // deref check-and-move go before the runtime member access check?
    else if (IsStaticMemberAccess(*cur)) { break; }
    else if (IsDeref(*cur)) { cur = postfix->Lhs.get(); }

    // A method call, in whatever form it was written (runtime access, static
    // access off a type + self=obj, indexing), is derived from its receiver;
    // The call's "self" argument, the method a step taken into it. A call of
    // anything else (a function, a value) hands back a temporary.
    else if (const auto call = postfix->Op->To<PostfixExpressionOperatorFunctionCallAst>(); call != nullptr) {
      const auto callee = postfix->Lhs.get();

      // If this is not a static or runtime member being called as a function,
      // then it is a free function. Todo: Namespaced free function?
      if (not IsStaticMemberAccess(*callee) and not IsRuntimeMemberAccess(*callee)) { return Nullopt; }

      // Get the "receiver" of the call, which is either the call's "self"
      // argument, or the variable. No "self" (namespaced free function or
      // static method) is also a free function.
      auto receiver = static_cast<Ast const*>(nullptr);
      for (const auto arg : call->Passed(meta).GetKeywordArgs()) {
        if (arg->Name->Val == "self") { receiver = arg->Val.get(); }
      }
      if (receiver == nullptr and IsRuntimeMemberAccess(*callee)) {
        receiver = callee->As<PostfixExpressionAst>()->Lhs.get();
      }
      if (receiver == nullptr) { return Nullopt; }

      // Get the operator from the postfix left-hand-side
      // of the function call operation. Add the part into
      // the steps for the memory location.
      const auto form_op = callee->As<PostfixExpressionAst>()->Op.get();
      const auto static_ = form_op->To<PostfixExpressionOperatorStaticMemberAccessAst>();
      const auto name = static_ != nullptr
        ? static_->Name->NameId()
        : form_op->As<PostfixExpressionOperatorRuntimeMemberAccessAst>()->Name->NameId();
      steps.push_back({.Name = name, .Opaque = true});
      cur = receiver;
    }

    // An index is the call it desugars to: "v[i]" is "v.index_ref(i)", "v[mut i]" "v.index_mut(i)", a step into what
    // "v" owns rather than into "v" itself (a "Vec" growing moves its buffer).
    else if (const auto index = postfix->Op->To<PostfixExpressionOperatorIndexAst>(); index != nullptr) {
      static const auto index_mut = spp::utils::Intern("index_mut");
      static const auto index_ref = spp::utils::Intern("index_ref");
      steps.push_back({.Name = index->TokMut != nullptr ? index_mut : index_ref, .Opaque = true});
      cur = postfix->Lhs.get();
    }

    // A "?" moves the value out of its operand, into a temporary.
    else if (postfix->Op->To<PostfixExpressionOperatorEarlyReturnAst>() != nullptr) { return Nullopt; }
    else { cur = postfix->Lhs.get(); }
  }

  // The root: a variable named outright, or a static member
  // reached through its type or namespace.
  auto root = cur->To<IdentifierAst>() != nullptr or IsStaticMemberAccess(*cur)
    ? scope.FindVarSymbolOutermost(*cur).first
    : nullptr;
  if (root == nullptr) { return Nullopt; }

  // Reverse the steps (they were built in reverse order).
  steps | genex::actions::reverse;

  // An "is" binding is a view: a name for a part of its owner, so
  // the place it names is that part ("y.a" is "o.val.a" for "o is
  // P(val as y)"), and every check of a place sees through it.
  while (IsView(*root)) {
    auto view_steps = root->ViewSteps
      | genex::views::transform([](const auto id) { return PlaceStep{.Name = id}; })
      | genex::to<Vec>();
    steps.insert(steps.begin(), view_steps.begin(), view_steps.end());
    root = root->ViewRoot;
  }
  return Place{.Root = root, .Steps = std::move(steps)};
}

auto spp::analyse::utils::regions::IsView(
  VariableSymbol const &sym) -> bool {
  return sym.Kind == scopes::VariableKind::FlowNarrowing
    and sym.ViewRoot != nullptr
    and sym.ViewRoot != &sym;
}

auto spp::analyse::utils::regions::Relate(
  Place const &p1, Place const &p2) -> MemRegionRelation {
  // Disjoint unless they hang off the same variable and agree
  // on every step the shorter one takes. Where they first
  // part ways, an opaque step on either side may still reach
  // the other.

  // If the two roots are not the same, then they must be
  // disjoint. Return as early guard.
  if (p1.Root != p2.Root) { return MemRegionRelation::Disjoint; }

  // Determine the lowest possible common set of steps by
  // the length of the steps vector.
  const auto common = std::min(p1.Steps.size(), p2.Steps.size());

  // If the interned identifier on the part lists are the same
  // then move into the next part. Otherwise, an opaque part
  // requires the overlapping tag (an index could cover any
  // part on the root), otherwise disjoint, like "a.b"/"a.c".
  for (auto i = 0uz; i < common; ++i) {
    if (p1.Steps[i] == p2.Steps[i]) { continue; }
    return p1.Steps[i].Opaque or p2.Steps[i].Opaque
      ? MemRegionRelation::Overlapping
      : MemRegionRelation::Disjoint;
  }

  // If "p1" is smaller, then it is containing the "p2". Other
  // way around means it is being contained by the broader "p2".
  return p1.Steps.size() <= p2.Steps.size()
    ? MemRegionRelation::Contains
    : MemRegionRelation::ContainedBy;
}

auto spp::analyse::utils::regions::PlaceAtOf(
  Ast const &ast, Scope const &scope, CompilerMetaData const &meta) -> PlaceAt {
  // Bind the ast into the place struct, and forward the ast
  // into the general place analysis function.
  return PlaceAt(ast, PlaceOf(ast, scope, meta));
}

auto spp::analyse::utils::regions::ResStep() -> PlaceStep {
  static const auto res = spp::utils::Intern("res");
  return {.Name = res, .Opaque = true};
}

auto spp::analyse::utils::regions::Reached(
  PlaceAt const &held, Opt<Place> const &through) -> PlaceAt {
  auto out = held;
  if (out.Of.has_value() and through.has_value()) { out.Of->Steps.append_range(through->Steps); }
  return out;
}

auto spp::analyse::utils::regions::Overlap(
  PlaceAt const &p1, PlaceAt const &p2) -> bool {
  // Either holding the other is an overlap; a value naming
  // no place shares memory with nothing.
  return p1.Of.has_value() and p2.Of.has_value()
    and Relate(*p1.Of, *p2.Of) != MemRegionRelation::Disjoint;
}

auto spp::analyse::utils::regions::FirstUnaccountedPart(
  VariableSymbol const &sym, Place const &region,
  ScopeManager const &sm) -> Str {
  // Nothing to walk without a type.
  if (sym.Type == nullptr) { Ice(*sym.Name, *sm.CurrentScope, "destructured variable has no type"); }

  // Walk the whole region, so that "a.b.c" lands on the type
  // of "c" and the scope that type resolves in.
  const auto [region_ref, region_scope] = DescendToPart(
    sym.TypeRefIn(*sm.CurrentScope), *sm.CurrentScope,
    region.Steps, region.Steps.size());
  if (region_ref.Symbol == nullptr or region_scope == nullptr) { return Str(); }

  // The caller has established that the pattern took this place
  // apart, so its parts are walked whether or not any of them
  // recorded a move.
  auto unaccounted = Str();
  ignore = RegionConsumed(
    region, region_ref, *region_scope, memory_state::StateOf(*sm.CurrentScope, sym).PartialMoves,
    unaccounted, true);
  return unaccounted;
}

/// [CHECKED]
auto spp::analyse::utils::regions::IsAttr(
  Ast const &expr, ScopeManager const &sm) -> bool {
  // Determine if the AST node is an attribute access, that exists (so we don't
  // get downstream nullptr/badptr issues).
  return IsRuntimeMemberAccess(expr) and
    sm.CurrentScope->FindVarSymbolOutermost(expr).first != nullptr;
}

auto spp::analyse::utils::regions::DescendToPart(
  TypeRef const &root, Scope const &root_scope, Vec<PlaceStep> const &steps,
  const std::size_t count) -> Pair<TypeRef, Scope const*> {
  // Start at the root type-ref and scope, and loop from the
  // 0th element upto the provided count or the number of steps.
  auto part = Pair{root, &root_scope};
  for (auto i = 0uz; i < count and i < steps.size(); ++i) {
    if (part.first.Symbol == nullptr or part.second == nullptr) { break; }

    // A step into a variant names the member it holds there
    // ("type_members::VariantMemberStep").
    if (const auto member = type_members::VariantMemberAt(part.first, steps[i].Name, *part.second)) {
      part = {*member, part.second};
      continue;
    }

    // For all the parts (field / tuple indexes) on the type,
    // if we find a match by interned id, save the type of it.
    auto next = Pair<TypeRef, Scope const*>{};
    for (auto const &[step, _, ref, where] : type_members::GetAllParts(part.first, *part.second)) {
      if (not steps[i].Opaque and step->NameId() == steps[i].Name) {
        next = {ref, where};
        break;
      }
    }

    // Move into the next part by setting the discovered next
    // part as the current part.
    part = next;
  }

  // The innermost processed part.
  return part;
}

auto spp::analyse::utils::regions::RegionConsumed(
  Place const &region, TypeRef const &type, Scope const &scope, Vec<PlaceAt> const &moves,
  Opt<Str&> unaccounted, const bool descend_regardless) -> bool {
  // If there is a registered move of the entire region,
  // then a full consume has been done, so return true.
  // Otherwise, detect if a different move contains the
  // region.
  auto touched = false;
  for (auto const &move : moves) {
    const auto relation = Relate(*move.Of, region);
    if (relation == MemRegionRelation::Contains) { return true; }
    if (relation == MemRegionRelation::ContainedBy) { touched = true; }
  }

  // If the region is not contained by any moves, then we
  // can skip individual checks, and return false here; an
  // early return optimization.
  if (not touched and not descend_regardless) {
    if (unaccounted.has_value() and unaccounted->empty()) { *unaccounted = PlaceText(region); }
    return false;
  }

  // A variant has no parts of its own to account for, but a move into
  // it went through the member it held there ("o.<Some[T]>.val"): that
  // member is then what has to be accounted for.
  for (auto const &member : type_members::VariantMemberRefs(type, scope)) {
    auto into = region;
    into.Steps.push_back({.Name = type_members::VariantMemberStep(member)});
    if (genex::any_of(moves, [&](auto const &move) { return Relate(*move.Of, into) != MemRegionRelation::Disjoint; })) {
      return RegionConsumed(into, member, scope, moves, unaccounted, descend_regardless);
    }
  }

  auto part = region;
  part.Steps.push_back({}); // Extra spot for temp "final" part.

  // Each part is checked on its own, under the name a
  // destructure would have recorded it by - an attribute's
  // own name, or an element's index. A copyable part was
  // never moved, so it never has to be accounted
  // for. If any part is unaccounted for, then nor is the
  // value holding it.
  for (auto const &[step, _, part_ref, part_scope] : type_members::GetAllParts(type, scope)) {
    if (not part_ref.IsMoveOnly()) { continue; }
    part.Steps.back() = {.Name = step->NameId()};
    if (not RegionConsumed(part, part_ref, *part_scope, moves, unaccounted)) { return false; }
  }

  // Nothing left behind, so at this point we know the value
  // is empty via all its partial moves.
  return true;
}
