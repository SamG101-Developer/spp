module spp.analyse.scopes.comp_key;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.comp_time_intrinsics;
import spp.asts.expression_ast;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.numbers;
import spp.utils.types;
import genex;
import std;

namespace spp::analyse::scopes {
  /// Whether a constant named through the "type" (a "TypeId"'s
  /// word) cannot be read yet: its type did not resolve, or
  /// is closed and its constant cannot be reached yet. An open
  /// type's constant is read once a substitution closes it.
  static auto MemberUnresolved(
    std::uint64_t type, spp::utils::InternedId name) -> bool;

  /// Fill a node's derived summaries ("CompKey::Named",
  /// "CompKey::HasSelf", "CompKey::HasUnread") from its parts, which are interned.
  static auto Summarise(CompKey &node) -> void;
}

auto spp::analyse::scopes::MemberUnresolved(
  const std::uint64_t type, const spp::utils::InternedId name) -> bool {
  // Check if the type has the unresolved flag set, or its
  // constant can't be reached.
  const auto owner = TypeIdOfWord(type);
  return owner->HasUnresolved
    or (IsClosedTypeId(owner) and utils::comp_generics::FindCompMemberId(owner, name) == nullptr);
}

auto spp::analyse::scopes::Summarise(
  CompKey &node) -> void {
  // Its own parameter, the parameters and "Self" of the type
  // a constant is named through or an object is of, then each part's, in order.
  node.HasUnread = node.IsUnread;
  if (node.Kind == CompKey::Part::Param) { node.Named.CompParams.push_back(node.ParamId); }
  if (node.Kind == CompKey::Part::Member or node.Kind == CompKey::Part::Object) {
    const auto owner = TypeIdOfWord(node.Type);
    node.Named.Add(ParamsNamedBy(owner));
    node.HasSelf = owner->HasSelf;
  }
  for (const auto type : node.Types) {
    node.Named.Add(ParamsNamedBy(TypeIdOfWord(type)));
    node.HasSelf = node.HasSelf or TypeIdOfWord(type)->HasSelf;
  }
  for (auto const *kid : node.Kids) {
    node.Named.Add(kid->Named);
    node.HasSelf = node.HasSelf or kid->HasSelf;
    node.HasUnread = node.HasUnread or kid->HasUnread;
  }

  // The right of an "and" waits for nothing while the left is open: it is
  // read if it comes to run ("comp_generics::ConditionId").
  if (node.IsCondition()) { node.HasUnread = node.Kids[0]->HasUnread; }
}

auto spp::analyse::scopes::InternCompKey(
  CompKey &&node) -> CompId {
  spp::utils::stats::Bump(spp::utils::stats::Counter::CompKeyInterns);
  auto &interned = InternedCompKeys();
  if (const auto hit = interned.find(node); hit != interned.end()) { return &*hit; }
  Summarise(node);
  return &*interned.emplace(std::move(node)).first;
}

auto spp::analyse::scopes::FoldOrOp(
  const spp::lex::SppTokenType op, const CompId lhs, const CompId rhs) -> CompKey {
  if (lhs->Kind == CompKey::Part::Value and rhs->Kind == CompKey::Part::Value) {
    if (auto folded = FoldCompValues(op, *lhs, *rhs); folded.has_value()) { return std::move(*folded); }
    return CompKey::OfOp(op, lhs, rhs);
  }

  // On any other values ("P(x=1) + P(x=2)") it is a call of their type's
  // operator, so is what that gives.
  auto key = CompKey::OfOp(op, lhs, rhs);
  if (not IsValueCompId(lhs) or not IsValueCompId(rhs)) { return key; }
  key.IsUnread = true;
  const auto value = utils::comp_generics::EvaluateOperation(InternCompKey(CompKey(key)));
  return value != nullptr ? *value : key;
}

/// [CHECKED]
auto spp::analyse::scopes::FoldCompValues(
  const spp::lex::SppTokenType op,
  CompKey const &lhs,
  CompKey const &rhs)
  -> Opt<CompKey> {
  namespace ct = utils::comp_time_intrinsics;

  // Two kinds of value (bool, integer, float) do not mix, nor do
  // two numbers of different types. An unsuffixed one takes the
  // other side's type, as it does in an expression ("n + 1" with
  // "n: USize"): an integer's value is converted to that type's
  // width, and one the type cannot hold does not fold. A shift's
  // count is its own type ("U32"), so a shift is typed by the
  // value shifted alone.
  if (lhs.Val.index() != rhs.Val.index()) { return Nullopt; }
  const auto is_shift = op == spp::lex::SppTokenType::TK_BIT_SHL or op == spp::lex::SppTokenType::TK_BIT_SHR;
  if (not is_shift and not lhs.Text.empty() and not rhs.Text.empty() and lhs.Text != rhs.Text) { return Nullopt; }
  const auto typed = [is_shift](CompKey const &key, CompKey const &other) -> Opt<CompKey> {
    if (is_shift or not key.Text.empty() or other.Text.empty()) { return key; }
    auto out = key;
    out.Text = other.Text;
    if (auto const *const value = key.AsInt(); value != nullptr) {
      const auto converted = spp::utils::numbers::ConvertInteger(*value, key.Text, other.Text);
      if (not converted.has_value()) { return Nullopt; }
      out = CompKey::OfInt(*converted, other.Text);
    }
    return out;
  };
  const auto typed_lhs = typed(lhs, rhs);
  const auto typed_rhs = typed(rhs, lhs);
  if (not typed_lhs.has_value() or not typed_rhs.has_value()) { return Nullopt; }

  // The operation is the intrinsic std's method for the operator
  // calls ("FoldBinaryOp"), so a key folds what a folded call
  // does, to the same value, and leaves unfolded what the call
  // raises, as it does a value no constant of its type can hold.
  const auto l = ct::LiteralOf(*typed_lhs);
  const auto r = ct::LiteralOf(*typed_rhs);
  if (l == nullptr or r == nullptr) {
    Ice("folding comp values that are neither bool, float nor integer");
  }
  const auto result = ct::FoldBinaryOp(op, *l, *r);
  return result != nullptr ? ct::ValueKeyOf(*result) : Nullopt;
}

auto spp::analyse::scopes::ParamsNamedBy(
  const CompId id) -> TypeIdParams const& {
  // Summarised when interned ("InternCompKey").
  static const auto none = TypeIdParams();
  return id != nullptr ? id->Named : none;
}

auto spp::analyse::scopes::CompPackIdOf(
  Vec<CompId> const &elems) -> CompId {
  auto spliced = Vec<CompId>();
  for (const auto elem : elems) {
    if (elem == nullptr) { return nullptr; }
    if (IsPackCompId(elem)) { spliced.append_range(elem->Kids); }
    else { spliced.push_back(elem); }
  }
  return InternCompKey(CompKey::OfPack(std::move(spliced)));
}

/// [CHECKED]
auto spp::analyse::scopes::IsPackCompId(
  const CompId id) -> bool {
  return id != nullptr and id->Kind == CompKey::Part::Pack;
}

auto spp::analyse::scopes::CompElementOf(
  const CompId of, const std::uint64_t index) -> CompId {
  if (of == nullptr) { return nullptr; }
  const auto has_elements = of->Kind == CompKey::Part::Pack or of->Kind == CompKey::Part::Tuple
    or of->Kind == CompKey::Part::Array;
  return has_elements and index < of->Kids.size() ? of->Kids[index] : nullptr;
}

auto spp::analyse::scopes::IsValueCompId(
  const CompId id) -> bool {
  // If all the parts of a comp id are values, tuples, arrays,
  // objects or packs, then the comp id can be considered a comp value.
  return id != nullptr and not id->Any([](CompKey const &part) {
    return part.Kind != CompKey::Part::Value
      and part.Kind != CompKey::Part::Literal
      and part.Kind != CompKey::Part::Pack
      and part.Kind != CompKey::Part::Tuple
      and part.Kind != CompKey::Part::Array
      and part.Kind != CompKey::Part::Object;
  });
}

/// [CHECKED]
auto spp::analyse::scopes::U64Of(
  const CompId id) -> Opt<std::uint64_t> {
  // Check the comp id is (internally) holding an integer, and
  // if so, cast it into a U64. Used for array sizes, atomics
  // in the llvm manual lowering, etc.
  const auto value = id != nullptr ? id->AsInt() : nullptr;
  return value != nullptr ? spp::utils::numbers::ApIntToU64(*value, id->Text) : Nullopt;
}

/// [CHECKED]
auto spp::analyse::scopes::IsConcreteCompId(
  const CompId id) -> bool {
  // No parameter, and no "Self" in a type it names a constant
  // through, as "IsConcreteTypeId" checks "HasSelf".
  return id != nullptr and id->Named.IsEmpty() and not id->HasSelf;
}

/// [CHECKED]
auto spp::analyse::scopes::IsReadableCompId(
  const CompId id) -> bool {
  // A readable comp id is a comp id that doesn't have any
  // unresolved parts. It can have generic parts however. One
  // keyed before it could be read is out of date once it can be.
  if (id == nullptr or (id->HasUnread and utils::comp_generics::IsEvaluatingKeys())) { return false; }
  return not id->Any([](CompKey const &part) {
    return (part.Kind == CompKey::Part::Member and not part.IsUnread and MemberUnresolved(part.Type, part.Name))
      or genex::any_of(part.Words, [](const auto word) { return CompKey::MarkOf(word) == CompKey::Mark::Unresolved; });
  });
}

/// [CHECKED]
auto spp::analyse::scopes::IsClosedCompId(
  const CompId id) -> bool {
  // A closed comp id is a concrete comp id that is also
  // readable.
  return IsConcreteCompId(id) and IsReadableCompId(id);
}

auto spp::analyse::scopes::ClearCompIds() -> void {
  InternedCompKeys().clear();
}
