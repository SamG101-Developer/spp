module;
#include <spp/macros.hpp>

module spp.analyse.scopes.type_key;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_generics;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.numbers;
import spp.utils.types;
import genex;
import llvm;
import std;

namespace spp::analyse::scopes {
  using Words = Span<std::uint64_t const>;

  /// The inverse of the string-to-word interner. This allows
  /// for strings to be re-created off of interning, once all
  /// processing with interning has been completed.
  static auto TextOfWord(const Word word) -> StrView;

  /// Convert a "word" into a "comp id", by inverting the cast.
  static auto CompIdOfWord(const Word word) -> CompId;

  static auto TagOf(const std::uint64_t word) -> TypeKey::Tag;

  static auto PayloadOf(const std::uint64_t word) -> std::uint64_t;

  /// Whether raw key words name a "Self" anywhere. Check
  /// the different type key tags, and perform the required
  /// behaviour.
  static auto WordsNameSelf(const Words words) -> bool;

  /// "StableKeyLess" for two interned types, and for two type
  /// words.
  static auto StableCompareIds(
    const TypeId lhs, const TypeId rhs) -> Ordering;

  /// "StableKeyLess" for two comp identities: part by part,
  /// a value by its value and a constant's type by its own
  /// order. Interned, so two that are alike in all of that
  /// are one node, unless a type in them ties on its name.
  static auto StableCompareNodes(
    CompKey const &lhs, CompKey const &rhs) -> Ordering;

  /// Two symbol words by what is fixed when the symbols are
  /// made: the name, then which was made first. Not the
  /// qualified name, which changes when a scope is re-parented:
  /// a variant keyed before and after would split into two
  /// identities. Every pointer a key holds after "Symbol" is
  /// a type symbol's.
  static auto StableCompareSymbols(
    const std::uint64_t lhs, const std::uint64_t rhs) -> Ordering;

  /// Stable comparison for the words (list of interned words),
  /// which maps into the other two stable sorting functions.
  static auto StableCompare(const Words lhs, const Words rhs) -> Ordering;

  /// What "HeaderOf" has read off each type id.
  static auto HeadMemo() -> StableMap<TypeId, TypeKeyHeader>&;

  /// What "ParamsNamedBy" has read off each type id.
  static auto ParamsMemo() -> StableMap<TypeId, TypeIdParams>&;

  /// A function type's arguments ("FunMov[Args, Out]") with "Void" taken out of
  /// its "Args" tuple, as a "Void" parameter is no parameter: "FunMov[(Void,), U]"
  /// is "FunMov[(), U]". Any other template's arguments are returned as they are.
  static auto WithoutVoidFnArgs(TypeSymbol const &tmpl, TypeId args) -> TypeId;

  /// The symbol a precompiled type ("TUP", "FUN_MOV", ...) was stamped with up
  /// front ("StampPrecompiledTypes"): there is no scope here to find it from.
  static auto PrecompiledSymbolOf(Shared<asts::TypeAst> const &type) -> TypeSymbol const*;

  /// A variant's arguments in their canonical form: its pack's
  /// members flattened (a member that is itself a variant, with
  /// no convention, is its members), deduplicated, and put in
  /// "StableKeyLess" order, which is its tags' order. Written in
  /// any order or nesting, one set of members is one identity.
  static auto CanonicalVariantArgs(TypeId args) -> TypeId;
}

/// [CHECKED]
auto spp::analyse::scopes::TextOfWord(const Word word) -> StrView {
  // Call the low level reverse intern function with a word
  // cast to an InternId type, to recreate the string (view).
  return spp::utils::InternedText(static_cast<spp::utils::InternedId>(word));
}

auto spp::analyse::scopes::CompIdOfWord(const Word word) -> CompId {
  return reinterpret_cast<CompId>(static_cast<std::uintptr_t>(word));
}

/// [CHECKED]
auto spp::analyse::scopes::TagOf(const std::uint64_t word) -> TypeKey::Tag {
  return static_cast<TypeKey::Tag>(word >> 56);
}

/// [CHECKED]
auto spp::analyse::scopes::PayloadOf(const std::uint64_t word) -> std::uint64_t {
  return word & ((std::uint64_t{1} << 56) - 1);
}

/// [CHECKED]
auto spp::analyse::scopes::WordsNameSelf(const Words words) -> bool {
  for (auto i = 0uz; i < words.size(); ++i) {
    switch (TagOf(words[i])) {
      // "Self" is parameter 0: the root truth.
      case TypeKey::Tag::TypeParam:
        if (PayloadOf(words[i]) == 0) { return true; }
        break;

      // For a type id, use the "HasSelf" flag to check
      // as its been set during construction.
      case TypeKey::Tag::TypeId:
        if (i + 1 < words.size() and TypeIdOfWord(words[i + 1])->HasSelf) { return true; }
        ++i;
        break;

      // For a comp id, its "HasSelf" summary: a constant named
      // through a "Self" owner type (ie Self::n).
      case TypeKey::Tag::CompId:
        if (i + 1 < words.size()) {
          if (const auto comp = CompIdOfWord(words[i + 1]); comp != nullptr and comp->HasSelf) { return true; }
        }
        ++i;
        break;

      // No work needed for a symbol.
      case TypeKey::Tag::Symbol:
        ++i;
        break;
      default:
        break;
    }
  }
  return false;
}

/// [CHECKED]
auto spp::analyse::scopes::StableCompareIds(
  const TypeId lhs, const TypeId rhs) -> Ordering {
  return lhs == rhs
    ? Ordering::equal
    : StableCompare(lhs->ViewWords(), rhs->ViewWords());
}

/// [CHECKED]
auto spp::analyse::scopes::StableCompareNodes(
  CompKey const &lhs, CompKey const &rhs) -> Ordering {
  if (&lhs == &rhs) { return Ordering::equal; }
  if (const auto c = lhs.Kind <=> rhs.Kind; std::is_neq(c)) { return c; }
  if (const auto c = lhs.Text <=> rhs.Text; std::is_neq(c)) { return c; }
  if (const auto c = spp::lex::TokToString(lhs.Op) <=> spp::lex::TokToString(rhs.Op); std::is_neq(c)) { return c; }
  for (auto i = 0uz; i < lhs.Words.size() and i < rhs.Words.size(); ++i) {
    if (lhs.Words[i] == rhs.Words[i]) { continue; }

    // Text by its spelling: its id is the order it was first seen.
    using Mark = CompKey::Mark;
    const auto mark = CompKey::MarkOf(lhs.Words[i]);
    const auto is_text = mark == Mark::Name or mark == Mark::Symbol or mark == Mark::Unresolved;
    if (not is_text or CompKey::MarkOf(rhs.Words[i]) != mark) { return lhs.Words[i] <=> rhs.Words[i]; }
    return TextOfWord(PayloadOf(lhs.Words[i])) <=> TextOfWord(PayloadOf(rhs.Words[i]));
  }
  if (const auto c = lhs.Words.size() <=> rhs.Words.size(); std::is_neq(c)) { return c; }
  if (const auto c = lhs.ParamId <=> rhs.ParamId; std::is_neq(c)) { return c; }
  if (lhs.Type != rhs.Type) {
    if (const auto c = StableCompareIds(TypeIdOfWord(lhs.Type), TypeIdOfWord(rhs.Type)); std::is_neq(c)) { return c; }
  }
  if (const auto c = spp::utils::InternedText(lhs.Name) <=> spp::utils::InternedText(rhs.Name); std::is_neq(c)) {
    return c;
  }
  if (const auto c = lhs.Val.index() <=> rhs.Val.index(); std::is_neq(c)) { return c; }
  if (const auto l = lhs.AsInt(); l != nullptr) {
    if (const auto c = spp::utils::numbers::CompareIntegers(*l, *rhs.AsInt(), lhs.Text); std::is_neq(c)) { return c; }
  }
  if (const auto l = lhs.AsFloat(); l != nullptr) {
    // By value (finite, of one format: the suffix compared above), then "-0.0" before "0.0".
    auto const &r = *rhs.AsFloat();
    switch (l->compare(r)) {
      case llvm::APFloat::cmpLessThan: return Ordering::less;
      case llvm::APFloat::cmpGreaterThan: return Ordering::greater;
      default: break;
    }
    if (const auto c = r.isNegative() <=> l->isNegative(); std::is_neq(c)) { return c; }
  }
  if (const auto l = lhs.AsBool(); l != nullptr) {
    if (const auto c = *l <=> *rhs.AsBool(); std::is_neq(c)) { return c; }
  }
  for (auto i = 0uz; i < lhs.Kids.size() and i < rhs.Kids.size(); ++i) {
    if (const auto c = StableCompareNodes(*lhs.Kids[i], *rhs.Kids[i]); std::is_neq(c)) { return c; }
  }
  if (const auto c = lhs.Kids.size() <=> rhs.Kids.size(); std::is_neq(c)) { return c; }
  for (auto i = 0uz; i < lhs.Types.size() and i < rhs.Types.size(); ++i) {
    if (const auto c = StableCompareIds(TypeIdOfWord(lhs.Types[i]), TypeIdOfWord(rhs.Types[i])); std::is_neq(c)) {
      return c;
    }
  }
  if (const auto c = lhs.Types.size() <=> rhs.Types.size(); std::is_neq(c)) { return c; }
  return lhs.IsUnread <=> rhs.IsUnread;
}

/// [CHECKED]
auto spp::analyse::scopes::StableCompareSymbols(
  const std::uint64_t lhs, const std::uint64_t rhs) -> Ordering {
  const auto l = reinterpret_cast<TypeSymbol const*>(static_cast<std::uintptr_t>(lhs));
  const auto r = reinterpret_cast<TypeSymbol const*>(static_cast<std::uintptr_t>(rhs));
  const auto l_name = l->Name != nullptr ? l->Name->ToView() : StrView();
  const auto r_name = r->Name != nullptr ? r->Name->ToView() : StrView();
  if (const auto c = l_name <=> r_name; std::is_neq(c)) { return c; }
  return l->Serial <=> r->Serial;
}

/// [CHECKED]
auto spp::analyse::scopes::StableCompare(const Words lhs, const Words rhs) -> Ordering {
  // The two keys are walked together while they are alike,
  // so their raw words line up: a pointer follows only a
  // "Symbol", "TypeId" or "CompId" tag.
  for (auto i = 0uz; i < lhs.size() and i < rhs.size(); ++i) {
    const auto tag = TagOf(lhs[i]);
    // When the two numbers don't line up, then compare the
    // text if they are both spellable, otherwise the original
    // number comparison.
    if (lhs[i] != rhs[i]) {
      if (tag == TypeKey::Tag::Unresolved and TagOf(rhs[i]) == tag) {
        return TextOfWord(PayloadOf(lhs[i])) <=> TextOfWord(PayloadOf(rhs[i]));
      }
      // An argument's parameter is ordered by its name, as it was when keys spelled it: a "ParamId" is minted in
      // the order things were analysed, which is no order to give a variant's members.
      if (tag == TypeKey::Tag::Arg and TagOf(rhs[i]) == tag) {
        return spp::utils::InternedText(ParamNameId(PayloadOf(lhs[i])))
          <=> spp::utils::InternedText(ParamNameId(PayloadOf(rhs[i])));
      }
      return lhs[i] <=> rhs[i];
    }

    // Only symbols, type ids and comp ids are comparable, so
    // if the tags aren't one of those, then continue to the
    // next part.
    if (tag != TypeKey::Tag::Symbol and tag != TypeKey::Tag::TypeId and tag != TypeKey::Tag::CompId) { continue; }
    if (++i == lhs.size() or i == rhs.size() or lhs[i] == rhs[i]) { continue; }
    const auto c = tag == TypeKey::Tag::Symbol
      ? StableCompareSymbols(lhs[i], rhs[i])
      : tag == TypeKey::Tag::TypeId
      ? StableCompareIds(TypeIdOfWord(lhs[i]), TypeIdOfWord(rhs[i]))
      : StableCompareNodes(*CompIdOfWord(lhs[i]), *CompIdOfWord(rhs[i]));
    if (std::is_neq(c)) { return c; }
  }

  // The shorter first, and then, as a last resort, the raw
  // words.
  if (const auto c = lhs.size() <=> rhs.size(); std::is_neq(c)) { return c; }
  return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
}

auto spp::analyse::scopes::HeadMemo() -> StableMap<TypeId, TypeKeyHeader>& {
  static auto memo = StableMap<TypeId, TypeKeyHeader>();
  return memo;
}

auto spp::analyse::scopes::ParamsMemo() -> StableMap<TypeId, TypeIdParams>& {
  static auto memo = StableMap<TypeId, TypeIdParams>();
  return memo;
}


SPP_MOD_BEGIN
/// [CHECKED]
auto spp::analyse::scopes::HeaderOf(
  const TypeId id) -> TypeKeyHeader const& {
  // Use the internally cached head on the type id if it exists. Define the
  // "remember" lambda that memoises the head for the type id.
  auto &memo = HeadMemo();
  if (id->_CachedHead != nullptr) { return *id->_CachedHead; }
  const auto remember = [id, &memo](
    TypeKeyHeader &&answer) -> TypeKeyHeader const& {
    auto const &kept = memo.emplace(id, std::move(answer)).first->second;
    id->_CachedHead = &kept;
    return kept;
  };
  const auto decode_parts = [](auto rest) {
    auto parts = Vec<TypeId>();
    while (not rest.empty()) {
      auto taken = 0uz;
      parts.push_back(TypeKey::_DecodePart(rest, taken));
      rest = rest.subspan(taken);
    }
    return parts;
  };

  // Define an empty header to fill, and the "words" which is the pair
  // [id-words-data, id-words-size].
  auto head = TypeKeyHeader();
  auto words = id->ViewWords();

  // If there is a convention present, extract it from the words and copy it
  // into the head. The convention is part of the head: "&Vec[Str]" heads as an
  // "&" "Inst" of "Vec".
  if (not words.empty() and TagOf(words[0]) == TypeKey::Tag::Conv) {
    head.Conv = PayloadOf(words[0]);
    words = words.subspan(1);
  }

  // If there are no words, then return the empty head at this point. Still
  // "remember" it, for the symbol.
  if (words.empty()) { return remember(std::move(head)); }

  // The potential convention has been removed, so the 0th words value is the
  // "kind". Save and bind it, then switch on it.
  head.Kind = TagOf(words[0]);
  switch (head.Kind) {
    // For a type parameter, just get the payload of the word and assign it as
    // the type param id property on the head.
    case TypeKey::Tag::TypeParam:
      head.TypeParamId = PayloadOf(words[0]);
      break;

    // If a symbol was interned into the slot, then assign to the pointer field,
    // via some reinterpret casts. The two fields are the tag and the symbol
    // pointer following it.
    case TypeKey::Tag::Symbol:
      if (words.size() >= 2) {
        head.Ptr = std::bit_cast<TypeSymbol*>(static_cast<std::uintptr_t>(words[1]));
      }
      break;

    // For an instantiation, we need 4+ words, for the inst tag, the symbol tag,
    // the symbol pointer, the length tag, followed by the arguments (can be
    // none for len=0).
    case TypeKey::Tag::Inst:
      if (words.size() >= 4 and TagOf(words[3]) == TypeKey::Tag::Len) {
        head.Ptr = std::bit_cast<TypeSymbol*>(static_cast<std::uintptr_t>(words[2]));
        auto args = TypeKey();
        args._AppendPartOf(*id, words.subspan(4, PayloadOf(words[3])));
        head.Args = InternTypeKey(std::move(args));

        // A variant is the variant template's instance: its members are its
        // pack's list, normalised as it was keyed ("InstanceIdOfArgs").
        if (head.Ptr != nullptr and head.Ptr == PrecompiledSymbolOf(asts::generate::common_types_precompiled::VAR)) {
          head.IsVariant = true;
          for (auto const &arg : spp::analyse::scopes::ArgsOf(head.Args)) {
            if (spp::analyse::scopes::IsPackTypeId(arg.TypeVal)) {
              head.VariantMembers.append_range(spp::analyse::scopes::HeaderOf(arg.TypeVal).PackElements);
            }
            else if (arg.TypeVal != nullptr) { head.VariantMembers.push_back(arg.TypeVal); }
          }
        }
      }
      break;

    // A type pack's list: the tag (with the count), then each element as a type
    // part.
    case TypeKey::Tag::Pack:
      head.PackElements = decode_parts(words.subspan(1));
      break;

    default: break;
  }

  // Cache the value and return it.
  return remember(std::move(head));
}

/// [CHECKED]
auto spp::analyse::scopes::BareOf(
  const TypeId id) -> TypeId {
  // For a type id that hasn't got a convention already, no work needs to be
  // done, so return the id as it is.
  if (id == nullptr or id->Words.empty()) { return id; }
  if (TagOf(id->Words[0]) != TypeKey::Tag::Conv) { return id; }

  // Use the internally cached "bare" on the type id, if it exists.
  if (id->_CachedBare != nullptr) { return id->_CachedBare; }

  // Define an empty bare to fill, and the "words" which is the pair
  // [id-words-data, id-words-size] (parts taken after the convention).
  auto key = TypeKey();
  key._AppendPartOf(*id, id->ViewWords().subspan(1));
  id->_CachedBare = InternTypeKey(std::move(key));
  return id->_CachedBare;
}

SPP_MOD_END

auto spp::analyse::scopes::ParamsNamedBy(const TypeId id) -> TypeIdParams const& {
  // For a type id that hasn't been param-extracted already,
  // no work needs to be done, so return the ids as they are.
  auto &memo = ParamsMemo();
  if (id->_CachedParams != nullptr) { return *id->_CachedParams; }

  // Define an empty bare to fill, and the "words" which is
  // the pair [id-words-data, id-words-size].
  auto out = TypeIdParams();

  // Iterate through each part of the word set. We can then
  // check the tag of each part. Example: Type[T, Str, n, 1]
  // where T and n are generic parameters from the enclosing
  // context (function).
  const auto words = id->ViewWords();
  for (auto i = 0uz; i < words.size(); ++i) {
    switch (TagOf(words[i])) {
      // For a type parameter, add the payload of the current
      // word. This would be if "T" was seen in the example,
      // via the TypeId for "T" (see the recursive call to the
      // ParamsNamedBy function).
      case TypeKey::Tag::TypeParam:
        if (const auto p = PayloadOf(words[i]); p != 0 and not genex::contains(out.TypeParams, p)) {
          out.TypeParams.push_back(p);
        }
        break;

      // Skip the symbol parts, and the symbol itself, as this
      // is not needed for getting the params.
      case TypeKey::Tag::Symbol:
        ++i;
        break;

      // For a TypeId, either T or Str, look into the generic
      // params represented by it. For T, it'll find TypeParam;
      // and for Str, a symbol => nothing to record.
      case TypeKey::Tag::TypeId: {
        out.Add(ParamsNamedBy(TypeIdOfWord(words[i + 1])));
        ++i;
        break;
      }

      // A comp value is one part whatever it is: both "n" and "1"
      // come into here, as "T" and "Str" go to "TypeId", and the
      // comp id's own "ParamsNamedBy" finds the parameters in it
      // ("n", and a type's it names a constant through, "Box[T]::n";
      // none for a value that did not key).
      case TypeKey::Tag::CompId: {
        out.Add(ParamsNamedBy(CompIdOfWord(words[i + 1])));
        ++i;
        break;
      }
      default:
        break;
    }
  }

  // Cache the result, and return it.
  auto const &kept = memo.emplace(id, std::move(out)).first->second;
  id->_CachedParams = &kept;
  return kept;
}

auto spp::analyse::scopes::ClearTypeIds() -> void {
  // The memos first: each is keyed by an interned key, and the
  // key points back at its entry ("_CachedHead", "_CachedParams").
  HeadMemo().clear();
  ParamsMemo().clear();
  InternedTypeKeys().clear();
}

auto spp::analyse::scopes::DoesTypeIdNameAnyGnParams(
  const TypeId id) -> bool {
  return not ParamsNamedBy(id).IsEmpty();
}

auto spp::analyse::scopes::StableKeyLess(
  TypeKey const &lhs, TypeKey const &rhs) -> bool {
  // The comparison uses the "stable compare" algorithm.
  return std::is_lt(StableCompare(
    lhs.ViewWords(), rhs.ViewWords()));
}

auto spp::analyse::scopes::ParamTypeId(
  const std::uint64_t param_id) -> TypeId {
  // Create a type key, push the param id into it under
  // the "type parameter" tag. Intern the key for caching.
  auto key = TypeKey();
  key.Push(TypeKey::Tag::TypeParam, param_id);
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::PackIdOf(
  Vec<TypeId> const &elems) -> TypeId {
  auto key = TypeKey();
  key.Push(TypeKey::Tag::Pack, elems.size());
  for (const auto elem : elems) {
    if (elem == nullptr) { spp::Ice("a type pack's element has no identity"); }
    key.PushTypePart(elem);
  }
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::WithoutVoidFnArgs(
  TypeSymbol const &tmpl, const TypeId args) -> TypeId {
  // The precompiled symbols, as stamped up front ("StampPrecompiledTypes"):
  // there is no scope here to find them from.
  using namespace asts::generate::common_types_precompiled;
  const auto is_fn = &tmpl == PrecompiledSymbolOf(FUN_MOV) or &tmpl == PrecompiledSymbolOf(FUN_MUT)
    or &tmpl == PrecompiledSymbolOf(FUN_REF);
  if (not is_fn) { return args; }
  auto const *const tup = PrecompiledSymbolOf(TUP);
  auto const *const void_sym = PrecompiledSymbolOf(VOID);
  if (tup == nullptr or void_sym == nullptr) { return args; }

  // The "Args" tuple's pack without its "Void" elements, as a tuple again (an
  // empty one is "Tup" itself, "InstanceIdOfArgs").
  const auto is_void = [void_sym](const TypeId elem) {
    auto const &head = spp::analyse::scopes::HeaderOf(elem);
    return head.Kind == TypeKey::Tag::Symbol and head.Conv == 0 and head.Symbol() == void_sym;
  };
  const auto same_comp = [](const CompId comp) { return comp; };
  const auto without_void_elems = [&](const TypeId pack) -> TypeId {
    if (not spp::analyse::scopes::IsPackTypeId(pack)) { return pack; }
    auto const &elems = spp::analyse::scopes::HeaderOf(pack).PackElements;
    if (not genex::any_of(elems, is_void)) { return pack; }
    return spp::analyse::scopes::PackIdOf(
      elems | genex::views::filter([&](const TypeId e) { return not is_void(e); }) | genex::to<Vec>());
  };
  const auto without_void = [&](const TypeId type) -> TypeId {
    auto const &head = spp::analyse::scopes::HeaderOf(type);
    if (head.Kind != TypeKey::Tag::Inst or head.Conv != 0 or head.Symbol() != tup) { return type; }
    const auto args_id = spp::analyse::scopes::MapArgsId(head.Args, without_void_elems, same_comp);
    return args_id != head.Args ? spp::analyse::scopes::InstanceIdOfArgs(*tup, args_id) : type;
  };

  // Only the "Args" argument (the first parameter, by its "ParamId", or the
  // first positional): a tuple "Out" keeps its "Void"s, as the value the
  // function returns does.
  const auto args_param = tmpl.FirstGnParamId();
  if (args_param == 0) { return args; }
  auto key = TypeKey();
  auto changed = false;
  for (auto arg : spp::analyse::scopes::ArgsOf(args)) {
    const auto is_args = arg.Named ? arg.Slot == args_param : arg.Slot == 0;
    if (arg.TypeVal != nullptr and is_args) {
      const auto value = without_void(arg.TypeVal);
      changed = changed or value != arg.TypeVal;
      arg.TypeVal = value;
    }
    key.PushArg(arg);
  }
  return changed ? spp::analyse::scopes::InternTypeKey(std::move(key)) : args;
}

auto spp::analyse::scopes::CanonicalVariantArgs(
  const TypeId args) -> TypeId {
  auto key = TypeKey();
  auto changed = false;
  for (auto arg : spp::analyse::scopes::ArgsOf(args)) {
    if (not spp::analyse::scopes::IsPackTypeId(arg.TypeVal)) {
      key.PushArg(arg);
      continue;
    }
    auto members = Vec<TypeId>();
    for (const auto member : spp::analyse::scopes::HeaderOf(arg.TypeVal).PackElements) {
      auto const &member_head = spp::analyse::scopes::HeaderOf(member);
      const auto flat = member_head.IsVariant and member_head.Conv == 0 ? member_head.VariantMembers : Vec{member};
      for (const auto m : flat) {
        if (not genex::contains(members, m)) { members.push_back(m); }
      }
    }
    members |= genex::actions::sort([](const TypeId a, const TypeId b) { return StableKeyLess(*a, *b); });
    const auto pack = spp::analyse::scopes::PackIdOf(members);
    changed = changed or pack != arg.TypeVal;
    arg.TypeVal = pack;
    key.PushArg(arg);
  }
  return changed ? InternTypeKey(std::move(key)) : args;
}

auto spp::analyse::scopes::PrecompiledSymbolOf(
  Shared<asts::TypeAst> const &type) -> TypeSymbol const* {
  using namespace asts::generate::common_types_precompiled;
  if (type == nullptr) { return nullptr; }
  const auto hit = TEMPLATE_SYMBOLS.find(type.get());
  return hit != TEMPLATE_SYMBOLS.end() ? hit->second.second : nullptr;
}

auto spp::analyse::scopes::InstanceIdOfArgs(
  TypeSymbol const &tmpl, TypeId args) -> TypeId {
  // A "Void" parameter is no parameter, of a function type too. A
  // variant's members are a set, in one order.
  args = WithoutVoidFnArgs(tmpl, args);
  auto const *const var = PrecompiledSymbolOf(asts::generate::common_types_precompiled::VAR);
  if (var == nullptr) { spp::Ice("an instance keyed before the precompiled templates are recorded"); }
  if (&tmpl == var) { args = CanonicalVariantArgs(args); }
  auto key = TypeKey();
  const auto all_args = spp::analyse::scopes::ArgsOf(args);
  const auto empty_packs = not all_args.empty() and genex::all_of(all_args, [](TypeIdArg const &arg) {
    if (arg.CompVal != nullptr) { return IsPackCompId(arg.CompVal) and arg.CompVal->Kids.empty(); }
    return spp::analyse::scopes::IsPackTypeId(arg.TypeVal)
      and spp::analyse::scopes::HeaderOf(arg.TypeVal).PackElements.empty();
  });
  if (empty_packs and &tmpl == PrecompiledSymbolOf(asts::generate::common_types_precompiled::TUP)) {
    key.PushSymbol(tmpl);
    return InternTypeKey(std::move(key));
  }
  key.Push(TypeKey::Tag::Inst);
  key.PushSymbol(tmpl);
  key.PushKey(*args);
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::IsPackTypeId(
  const TypeId id) -> bool {
  return id != nullptr and spp::analyse::scopes::HeaderOf(id).Kind == TypeKey::Tag::Pack;
}

auto spp::analyse::scopes::IsSelfTypeId(
  const TypeId id) -> bool {
  if (id == nullptr) { return false; }
  auto const &head = spp::analyse::scopes::HeaderOf(id);
  return head.Kind == TypeKey::Tag::TypeParam and head.TypeParamId == 0;
}

auto spp::analyse::scopes::TypeParamIdOf(
  const TypeId id) -> Opt<std::uint64_t> {
  if (id == nullptr) { return Nullopt; }
  auto const &head = spp::analyse::scopes::HeaderOf(id);
  return head.Kind == TypeKey::Tag::TypeParam ? Opt<std::uint64_t>(head.TypeParamId) : Nullopt;
}

auto spp::analyse::scopes::ParamCompId(
  const std::uint64_t param_id) -> CompId {
  // Create comp key from the param id and intern it for
  // caching.
  return InternCompKey(CompKey::OfParam(param_id));
}

auto spp::analyse::scopes::IsConcreteTypeId(
  const TypeId id) -> bool {
  // A type is "concrete" if it has no generic parameters
  // ("Self" treated as generic). It can have unresolved
  // parts however.
  return id != nullptr and not id->HasSelf and not DoesTypeIdNameAnyGnParams(id);
}

auto spp::analyse::scopes::IsClosedTypeId(
  const TypeId id) -> bool {
  // A closed type is a concrete type that doesn't have any
  // unresolved parts.
  return IsConcreteTypeId(id) and not id->HasUnresolved;
}

SPP_MOD_BEGIN
/// [CHECKED]
auto spp::analyse::scopes::ArgsOf(const TypeId args) -> TypeIdArgs {
  // Decode each argument in turn, into a list held inline for the
  // usual number of arguments.
  auto out = TypeIdArgs();
  if (args == nullptr) { return out; }
  auto words = args->ViewWords();
  while (const auto arg = TypeKey::_DecodeArg(words)) {
    out.push_back(*arg);
  }
  return out;
}

/// [CHECKED]
auto spp::analyse::scopes::FindArgOf(
  const TypeId args, const std::uint64_t param_id) -> Opt<TypeIdArg> {
  // Decode the arguments one at a time, stopping at the first one for the
  // parameter.
  if (args == nullptr) { return Nullopt; }
  auto words = args->ViewWords();
  while (const auto arg = TypeKey::_DecodeArg(words)) {
    if (arg->Named and arg->Slot == param_id) { return arg; }
  }
  return Nullopt;
}

auto spp::analyse::scopes::MapArgsId(
  const TypeId args, FuncRef<TypeId(TypeId)> on_type, FuncRef<CompId(CompId)> on_comp) -> TypeId {
  // Each argument re-encoded as it was decoded: its parameter (or position),
  // then its mapped value.
  auto key = TypeKey();
  auto changed = false;
  for (auto arg : spp::analyse::scopes::ArgsOf(args)) {
    if (arg.CompVal != nullptr) {
      const auto value = on_comp(arg.CompVal);
      if (value == nullptr) { return nullptr; }
      changed = changed or value != arg.CompVal;
      arg.CompVal = value;
    }
    else {
      const auto value = on_type(arg.TypeVal);
      if (value == nullptr) { return nullptr; }
      changed = changed or value != arg.TypeVal;
      arg.TypeVal = value;
    }
    key.PushArg(arg);
  }
  return changed ? spp::analyse::scopes::InternTypeKey(std::move(key)) : args;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeIdParams::Add(TypeIdParams const &other) -> void {
  for (const auto t : other.TypeParams) { if (not genex::contains(TypeParams, t)) { TypeParams.push_back(t); } }
  for (const auto c : other.CompParams) { if (not genex::contains(CompParams, c)) { CompParams.push_back(c); } }
}

auto spp::analyse::scopes::TypeKey::_DecodeArg(
  Span<const Word> &words) -> Opt<TypeIdArg> {
  // The parameter (or position) word, then the value. Cut short after the
  // parameter, nothing is decoded.
  if (words.empty()) { return Nullopt; }
  auto arg = TypeIdArg{
    .Named = TagOf(words[0]) == Tag::Arg, .Slot = PayloadOf(words[0])
  };
  words = words.subspan(1);
  if (words.empty()) { return Nullopt; }

  // Comp arg.
  if (TagOf(words[0]) == Tag::CompId) {
    if (words.size() < 2) { return Nullopt; }
    arg.CompVal = CompIdOfWord(words[1]);
    words = words.subspan(2);
    return arg;
  }

  // Type arg.
  else {
    auto taken = 0uz;
    arg.TypeVal = _DecodePart(words, taken);
    words = words.subspan(taken);
    return arg;
  }
}

auto spp::analyse::scopes::TypeKey::PushTypePart(
  const TypeId id)
  -> void {
  // If the part is not resolved, push its key inline, otherwise push its id.
  if (id->HasUnresolved) { PushKey(*id); }
  else { PushTypeId(id); }
}

auto spp::analyse::scopes::TypeKey::PushCompPart(
  const CompId id) -> void {
  // Push the comp id in, and then do a recursive "self" and
  // "unresolved" flag check.
  PushCompId(id);
  if (id == nullptr) { return; }
  HasSelf = HasSelf or id->HasSelf;
  HasUnresolved = HasUnresolved or not IsReadableCompId(id);
  HasUnevaluated = HasUnevaluated or id->HasUnread;
}

auto spp::analyse::scopes::TypeKey::PushArg(
  TypeIdArg const &arg) -> void {
  Push(arg.Named ? Tag::Arg : Tag::Pos, arg.Slot);
  if (arg.TypeVal != nullptr) { PushTypePart(arg.TypeVal); }
  else { PushCompPart(arg.CompVal); }
}

auto spp::analyse::scopes::TypeKey::_DecodePart(
  const Span<const Word> words,
  std::size_t &taken) -> TypeKey const* {
  // If we are looking at a type id, update the mutable
  // reference and return the type key found there.
  if (TagOf(words[0]) == TypeKey::Tag::TypeId) {
    taken = 2;
    return TypeIdOfWord(words[1]);
  }

  // Otherwise, get the length of the payload, set the
  // "taken" to that + 1 (cover the tag).
  const auto len = PayloadOf(words[0]);
  taken = 1 + len;

  // Create a key and append all the leftover words
  // into it, with a "Self" check. Only an unresolved part is
  // held inline ("PushTypePart"). Intern the result.
  const auto part = words.subspan(1, len);
  auto key = TypeKey();
  key.HasUnresolved = true;
  key.HasSelf = WordsNameSelf(part);
  for (const auto word : part) { key._Append(word); }
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::TypeKeyHeader::Symbol() const -> TypeSymbol* {
  // Set only for a symbol, an instantiation or a variant.
  return Ptr;
}

auto spp::analyse::scopes::TypeKeyHeader::IsInstance() const -> bool {
  // An instantiation or variant is an instance.
  return Kind == TypeKey::Tag::Inst;
}

SPP_MOD_END
