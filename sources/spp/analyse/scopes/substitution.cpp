module;
#include <spp/macros.hpp>

module spp.analyse.scopes.substitution;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_generics;
import spp.utils.ice;
import spp.utils.types;
import genex;
import std;

namespace spp::analyse::scopes {
  namespace {
    /// A memo entry's key: an interned identity and the
    /// interned substitution ("SubstId"), a pair of pointers.
    struct MemoHash {
      using is_avalanching = void;

      template <typename Id>
      auto operator()(Pair<Id, TypeId> const &p) const noexcept -> std::uint64_t {
        const auto first = reinterpret_cast<std::uintptr_t>(p.first);
        const auto second = reinterpret_cast<std::uintptr_t>(p.second);
        return Hash<std::uint64_t>()(first * 0x9E3779B97F4A7C15ull ^ second);
      }
    };
  }

  /// The cache for generic substitution for types.
  static auto TypeMemo() -> Map<Pair<TypeId, TypeId>, TypeId, MemoHash>&;

  /// The cache for generic substitution for comps.
  static auto CompMemo() -> Map<Pair<CompId, TypeId>, CompId, MemoHash>&;

  /// A type identity rewritten part by part under "subst"
  /// (the type twin of "RewriteCompId"), memoised per ("id",
  /// "subst") once nothing in it is unresolved. Branches on
  /// the kind of its head ("HeaderOf").
  static auto RewriteTypeId(const TypeId id, GenericSubst const &subst, const TypeId subst_id) -> TypeId;

  /// A comp identity rewritten part by part under "subst"
  /// (the comp twin of "RewriteTypeId"), memoised per ("id",
  /// "subst") once nothing in it is unresolved. Include
  /// folding, and binary operator collapsing.
  static auto RewriteCompId(const CompId id, GenericSubst const &subst, const TypeId subst_id) -> CompId;

  /// The "subst" as one interned key, so a memo entry is a
  /// pair of pointers.
  static auto SubstId(GenericSubst const &subst) -> TypeId;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeMemo() -> Map<Pair<TypeId, TypeId>, TypeId, MemoHash>& {
  static auto memo = Map<Pair<TypeId, TypeId>, TypeId, MemoHash>();
  return memo;
}

/// [CHECKED]
auto spp::analyse::scopes::CompMemo() -> Map<Pair<CompId, TypeId>, CompId, MemoHash>& {
  static auto memo = Map<Pair<CompId, TypeId>, CompId, MemoHash>();
  return memo;
}

/// [CHECKED]
auto spp::analyse::scopes::RewriteTypeId(const TypeId id, GenericSubst const &subst, const TypeId subst_id) -> TypeId {
  auto &memo = TypeMemo();
  if (const auto hit = memo.find({id, subst_id}); hit != memo.end()) { return hit->second; }

  const auto rewritten = [&]() -> TypeId {
    auto const &head = HeaderOf(id);
    switch (head.Kind) {
      // For type parameters ("Self" is 0), use the bound type
      // function so that the cache is reused (indexed with
      // interning), otherwise return the id back. Handle the
      // convention if there is one.
      case TypeKey::Tag::TypeParam: {
        const auto bound = subst.TypeOf(head.TypeParamId);
        if (bound == nullptr) { return id; }
        if (head.Conv == 0) { return bound; }

        // A convention written on the parameter ("&T") is kept
        // over the one the bound type carries.
        auto key = TypeKey();
        key.Push(TypeKey::Tag::Conv, head.Conv);
        key.PushSpliced(*BareOf(bound));
        return InternTypeKey(std::move(key));
      }

      // An empty key is no type, as a real unresolved one marks
      // itself.
      case TypeKey::Tag::Unresolved:
        return id->HasUnresolved ? id : nullptr;

      case TypeKey::Tag::Symbol:
        return id;

      // For an instantiation, push the convention, the tag,
      // the template symbol (off the head), and finally the
      // args, themselves re-written. Intern the result. A
      // variant's members are put back in their one order as
      // it is keyed ("InstanceIdOfArgs").
      case TypeKey::Tag::Inst: {
        if (head.Symbol() == nullptr or head.Args == nullptr) {
          Ice("instantiation identity has no template or arguments");
        }
        const auto args = MapArgsId(
          head.Args, [&](const TypeId type) { return RewriteTypeId(type, subst, subst_id); },
          [&](const CompId comp) { return RewriteCompId(comp, subst, subst_id); });
        if (args == nullptr) { return nullptr; }
        const auto inst = InstanceIdOfArgs(*head.Symbol(), args);
        if (head.Conv == 0) { return inst; }
        auto key = TypeKey();
        key.Push(TypeKey::Tag::Conv, head.Conv);
        key.PushSpliced(*inst);
        return InternTypeKey(std::move(key));
      }

      // A type pack's list: each element rewritten, one bound to
      // a list of its own ("Tup[A, Ts]" with "Ts" bound to "B, C")
      // spliced in.
      case TypeKey::Tag::Pack: {
        auto elems = Vec<TypeId>();
        for (const auto written : head.PackElements) {
          const auto elem = RewriteTypeId(written, subst, subst_id);
          if (elem == nullptr) { return nullptr; }
          if (HeaderOf(elem).Kind == TypeKey::Tag::Pack) { elems.append_range(HeaderOf(elem).PackElements); }
          else { elems.push_back(elem); }
        }
        return PackIdOf(elems);
      }
      default:
        return nullptr;
    }
  }();

  // A part that cannot be read yet (a constant whose "sup"
  // block is not attached marks the key unresolved), or
  // rewritten at all, is rewritten again next time, as the
  // comp side's is.
  if (rewritten != nullptr and not rewritten->HasUnresolved and not rewritten->HasUnevaluated) {
    memo.emplace(Pair<TypeId, TypeId>{id, subst_id}, rewritten);
  }
  return rewritten;
}

/// [CHECKED]
auto spp::analyse::scopes::RewriteCompId(const CompId id, GenericSubst const &subst, const TypeId subst_id) -> CompId {
  auto &memo = CompMemo();
  if (const auto hit = memo.find({id, subst_id}); hit != memo.end()) { return hit->second; }

  const auto rewritten = [&]() -> CompId {
    switch (id->Kind) {
      // A value (literal) names nothing to substitute.
      case CompKey::Part::Value:
        return id;

      // An opaque expression is read with the substitution
      // applied, and keyed again; so is a call keyed before it
      // could be evaluated.
      case CompKey::Part::Opaque:
        return IsConcreteCompId(id) and IsReadableCompId(id) ? id : Scope::SubstituteOpaque(id, subst);

      // For members of a type, substitute the type with
      // the generics. If the type is now closed, get the
      // cmp member off of it. Otherwise, intern the member
      // access.
      case CompKey::Part::Member: {
        const auto owner = SubstituteTypeId(TypeIdOfWord(id->Type), subst);
        return owner != nullptr ? utils::comp_generics::MemberCompId(owner, id->Name) : nullptr;
      }

      // For a comp param part, call the bound function to
      // pull it out the cache map.
      case CompKey::Part::Param: {
        const auto bound = subst.CompOf(id->ParamId);
        return bound != nullptr ? bound : id;
      }

      // For a comp pack's list, a tuple or an array, rewrite each
      // element; one bound to a pack's list is spliced in, as
      // a type pack's is ("RewriteTypeId").
      case CompKey::Part::Pack:
      case CompKey::Part::Tuple:
      case CompKey::Part::Array: {
        auto elems = Vec<CompId>();
        for (const auto elem : id->Kids) {
          const auto value = RewriteCompId(elem, subst, subst_id);
          if (value == nullptr) { return nullptr; }
          if (IsPackCompId(value)) {
            elems.insert(elems.end(), value->Kids.begin(), value->Kids.end());
            continue;
          }
          elems.push_back(value);
        }
        return InternCompKey(CompKey{.Kind = id->Kind, .Kids = std::move(elems)});
      }

      // An object is its type and each attribute's value, both
      // rewritten.
      case CompKey::Part::Object: {
        const auto type = RewriteTypeId(TypeIdOfWord(id->Type), subst, subst_id);
        if (type == nullptr) { return nullptr; }
        auto attrs = Vec<CompId>();
        for (const auto attr : id->Kids) {
          const auto value = RewriteCompId(attr, subst, subst_id);
          if (value == nullptr) { return nullptr; }
          attrs.push_back(value);
        }
        return InternCompKey(CompKey::OfObject(TypeIdWord(type), std::move(attrs)));
      }

      // For the binary operator, rewrite the left- and
      // right-hand-side operands, and fold them with the
      // operator. Intern the result.
      case CompKey::Part::Op: {
        const auto lhs = RewriteCompId(id->Kids[0], subst, subst_id);
        const auto rhs = RewriteCompId(id->Kids[1], subst, subst_id);
        if (lhs == nullptr or rhs == nullptr) { return nullptr; }
        if (id->Text == ".") {
          const auto index = U64Of(rhs);
          if (const auto element = index.has_value() ? CompElementOf(lhs, *index) : nullptr; element != nullptr) {
            return element;
          }
          return InternCompKey(CompKey::OfOp(id->Text, lhs, rhs));
        }
        return InternCompKey(FoldOrOp(id->Text, lhs, rhs));
      }

      default:
        return nullptr;
    }
  }();

  // A constant that cannot be read yet is read again next
  // time: its "sup" block may be attached by then.
  const auto unevaluated = rewritten != nullptr and rewritten->Any([](CompKey const &part) { return part.IsUnread; });
  if (IsReadableCompId(rewritten) and not unevaluated) { memo.emplace(Pair<CompId, TypeId>{id, subst_id}, rewritten); }
  return rewritten;
}

/// [CHECKED]
auto spp::analyse::scopes::SubstId(GenericSubst const &subst) -> TypeId {
  // Extract the type and comp parameters from the
  // substitution object, and sort them.
  auto types = Vec<Pair<std::uint64_t, TypeId>>();
  auto comps = Vec<Pair<std::uint64_t, CompId>>();
  subst.ForEach([&](const std::uint64_t pid, const GnId id) {
    if (id.IsType()) { types.emplace_back(pid, id.Type); }
    else { comps.emplace_back(pid, id.Comp); }
  });
  types |= genex::actions::sort;
  comps |= genex::actions::sort;

  // Each binding as an argument, "[Arg param]" then its value:
  // the types, then the comp values. A parameter's id is unique
  // across both kinds, and the value's own tag ("TypeId" or
  // "CompId") says which a binding is. Intern the result (an
  // identity that is no type: only a memo's key).
  auto key = TypeKey();
  for (auto const &[param, type] : types) {
    key.Push(TypeKey::Tag::Arg, param);
    key.PushTypeId(type);
  }
  for (auto const &[param, value] : comps) {
    key.Push(TypeKey::Tag::Arg, param);
    key.PushCompId(value);
  }
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::SettledTypeId(
  const TypeId id) -> TypeId {
  if (id == nullptr or not id->HasUnevaluated or not utils::comp_generics::IsEvaluatingKeys()) { return id; }
  const auto subst = GenericSubst();
  const auto settled = RewriteTypeId(id, subst, SubstId(subst));
  return settled != nullptr and not settled->HasUnresolved ? settled : id;
}

/// [CHECKED]
auto spp::analyse::scopes::SubstituteTypeId(
  const TypeId id, GenericSubst const &subst) -> TypeId {
  // Rewrite the substitution into the "id".
  if (id == nullptr) { return nullptr; }
  if (subst.IsEmpty()) { return id->HasUnresolved ? nullptr : id; }
  const auto result = RewriteTypeId(id, subst, SubstId(subst));
  return result == nullptr or result->HasUnresolved ? nullptr : result;
}

/// [CHECKED]
auto spp::analyse::scopes::SubstituteCompId(
  const CompId id, GenericSubst const &subst) -> CompId {
  // Rewrite the substitution into the "id".
  if (id == nullptr) { return nullptr; }
  return RewriteCompId(id, subst, SubstId(subst));
}

auto spp::analyse::scopes::ClearSubstitutionMemos() -> void {
  TypeMemo().clear();
  CompMemo().clear();
}

SPP_MOD_BEGIN
auto spp::analyse::scopes::ExprSubst::In(
  Scope const &scope, GenericSubst bindings) -> ExprSubst {
  return {.Bindings = std::move(bindings), .Written = &scope, .Reading = &scope};
}

auto spp::analyse::scopes::ExprSubst::Across(
  Scope const &written, GenericSubst bindings, Scope const &reading) -> ExprSubst {
  return {.Bindings = std::move(bindings), .Written = &written, .Reading = &reading};
}

SPP_MOD_END
