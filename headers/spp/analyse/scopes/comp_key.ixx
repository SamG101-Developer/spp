module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.comp_key;
import spp.analyse.scopes.type_key;
import spp.lex.tokens;
import spp.utils.interner;
import spp.utils.stats;
import spp.utils.types;
import genex;
import llvm;
import std;

namespace spp::analyse::scopes {
  /// An integer comp value: its bits at its type's width ("utils::numbers::IntResult"), so one value of a type is one
  /// bit pattern. The key's suffix says the type, and so how the bits read.
  SPP_EXP_CLS struct IntValue {
    llvm::APInt Value;

    auto operator==(IntValue const &that) const -> bool {
      return Value.getBitWidth() == that.Value.getBitWidth() and Value == that.Value;
    }
  };

  /// A float comp value: the value in its type's format. One value is one bit pattern there, so two are the same
  /// exactly when their bits are: "-0.0" is its own value, as it is at run time (it divides to "-inf").
  SPP_EXP_CLS struct FloatValue {
    llvm::APFloat Value;

    auto operator==(FloatValue const &that) const -> bool {
      return Value.bitwiseIsEqual(that.Value);
    }
  };
  /// The "comp key" is an identity that a comp expression is tagged as. It
  /// holds all the internal expressions, performs folding where possible etc,
  /// in order to unify A[1 + 2] and A[3] etc. Uses a tree structure rather than
  /// the type-like flat vector, for folding purposes.
  SPP_EXP_CLS struct CompKey {
    /// A large set of possible types of a comp, which might require certain
    /// behaviour and handling.
    enum class Part : std::uint8_t {
      Value, Param, Pack, Op, Opaque, Member, Tuple, Array, Object, Literal
    };

    /// The kind is on the node because the node takes part in the tree itself,
    /// rather than holding a vector of nodes.
    Part Kind = Part::Value;

    /// What a word of an "Opaque" key says ("Words"): a part that is missing; a
    /// detail of a node (its kind, a token, a count); a name the expression
    /// declares, or of a member; the full name of what a name means; that the
    /// next of "Kids" or of "Types" goes here; or the text of a name or a type
    /// nothing was found for. A "Type" with a detail of 1 is what the part
    /// before it is held as ("KeyWalk::_MarkHeld").
    enum class Mark : std::uint8_t {
      None, Detail, Name, Symbol, Kid, Type, Unresolved
    };

    /// "Value": an [integer/float]'s type suffix; "Literal": what it decodes to
    Str Text;

    /// "Op": the operator ("TK_ADD"), or "TK_DOT" for an element ("ws.0").
    spp::lex::SppTokenType Op = spp::lex::SppTokenType::SP_NO_TOK;

    /// "Opaque": how the expression is built, in the order its parts are
    /// walked ("KeyWalk"), each a "Mark" and its detail.
    Vec<std::uint64_t> Words;

    /// "Param": the comp parameter's "ParamId"
    std::uint64_t ParamId = 0;

    /// "Pack", "Tuple", "Array": the elements; "Op": the two operands; "Opaque": each
    /// comp parameter and literal in it, in order; "Object": each attribute's
    /// value, in the order the class declares them. Each is interned
    /// with "InternCompKey", as a type key's nested types are, so a node's
    /// equality and hash read one pointer per part rather than walking the
    /// parts.
    Vec<CompKey const*> Kids;

    /// "Member": the type the constant is named through, as its "TypeId"'s
    /// word; "Object": the type it is of.
    std::uint64_t Type = 0;

    /// "Opaque": each type in it, in order, as its "TypeId"'s word.
    Vec<std::uint64_t> Types;

    /// "Opaque": whether it was keyed before it could be read: a call
    /// naming nothing open, which is what it evaluates to
    /// ("comp_generics::EvaluateKeyed"), or an object, which is its
    /// attributes ("comp_generics::AnalyseKeyed"). "Member": a constant
    /// with no value yet ("comp_generics::MemberCompId").
    bool IsUnread = false;

    /// "Member": the constant's name, by its interned id.
    spp::utils::InternedId Name = spp::utils::InternedId::Empty;

    /// "Value": the value, an integer, a float or a bool. These are the only 3
    /// literals that will fill a cmp raw; an array or a tuple of them is its
    /// elements ("Array", "Tuple").
    Variant<IntValue, FloatValue, bool> Val;

    /// Derived from the parts above when the node is interned ("InternCompKey"),
    /// as a type key's "HasSelf" and "ParamsNamedBy" are: the parameters it
    /// names, a comp parameter of its own and those of each type it names a
    /// constant through ("Box[T]::n" names "T"); and whether such a type names
    /// "Self" ("Self::n"). Not part of the identity.
    TypeIdParams Named;
    bool HasSelf = false;

    /// Derived too: whether this node or any below it that runs "IsUnread".
    bool HasUnread = false;

    /// Create a comp key part for an integer literal, using its big int
    /// internal value, and type suffix.
    static auto OfInt(llvm::APInt const &value, const StrView suffix) -> CompKey {
      return {.Kind = Part::Value, .Text = Str(suffix), .Val = IntValue{value}};
    }

    /// Create a comp key part for a float, by its value in its type's format (finite), and its type suffix.
    static auto OfFloat(llvm::APFloat value, const StrView suffix) -> CompKey {
      return {.Kind = Part::Value, .Text = Str(suffix), .Val = FloatValue{std::move(value)}};
    }

    /// Create a comp key part for a bool literal, using the raw bool value.
    static auto OfBool(const bool value) -> CompKey {
      return {.Kind = Part::Value, .Val = value};
    }

    /// A comp parameter, by its "ParamId".
    static auto OfParam(const std::uint64_t param_id) -> CompKey {
      return {.Kind = Part::Param, .ParamId = param_id};
    }

    /// A constant named through a type ("Box[S32]::N"): the type by its
    /// "TypeId"'s word, and the constant's name.
    static auto OfMember(
      const std::uint64_t type, const spp::utils::InternedId name, const bool is_unread = false) -> CompKey {
      return {.Kind = Part::Member, .Type = type, .IsUnread = is_unread, .Name = name};
    }

    /// A literal that "Val" cannot hold (a char, a string): a value all the
    /// same, by what it decodes to, which names nothing.
    static auto OfLiteral(Str decoded) -> CompKey {
      return {.Kind = Part::Literal, .Text = std::move(decoded)};
    }

    /// The fallback for an expression with no part of its own, to be filled in ("KeyWalk").
    static auto OfOpaque() -> CompKey {
      return {.Kind = Part::Opaque};
    }

    /// A word of an "Opaque" key, and what it says.
    static auto WordOf(const Mark mark, const std::uint64_t detail) -> std::uint64_t {
      return static_cast<std::uint64_t>(mark) << 56 | detail;
    }

    static auto MarkOf(const std::uint64_t word) -> Mark {
      return static_cast<Mark>(word >> 56);
    }

    /// A comp pack's list of interned elements.
    static auto OfPack(Vec<CompKey const*> elems) -> CompKey {
      return {.Kind = Part::Pack, .Kids = std::move(elems)};
    }

    /// A tuple value of interned elements.
    static auto OfTuple(Vec<CompKey const*> elems) -> CompKey {
      return {.Kind = Part::Tuple, .Kids = std::move(elems)};
    }

    /// An array value of interned elements, a repeated one ("[x; 2_uz]") as its
    /// copies.
    static auto OfArray(Vec<CompKey const*> elems) -> CompKey {
      return {.Kind = Part::Array, .Kids = std::move(elems)};
    }

    /// An object: its type, and the value of every attribute, one left out as its default.
    static auto OfObject(const std::uint64_t type, Vec<CompKey const*> attrs) -> CompKey {
      return {.Kind = Part::Object, .Kids = std::move(attrs), .Type = type};
    }

    /// The binary expression where its two operands are stored as kids and the
    /// operator as its token.
    static auto OfOp(const spp::lex::SppTokenType op, CompKey const *lhs, CompKey const *rhs) -> CompKey {
      return {.Kind = Part::Op, .Op = op, .Kids = {lhs, rhs}};
    }

    /// Whether this is an "and" or an "or", whose left says if its right runs.
    SPP_ATTR_NODISCARD auto IsCondition() const -> bool {
      return Op == spp::lex::SppTokenType::KW_AND or Op == spp::lex::SppTokenType::KW_OR;
    }

    /// The reverse integer creator - extract the integer value from a node.
    SPP_ATTR_NODISCARD auto AsInt() const -> llvm::APInt const* {
      auto const *const value = Kind == Part::Value ? get_if<IntValue>(&Val) : nullptr;
      return value != nullptr ? &value->Value : nullptr;
    }

    /// The reverse float creator - extract the float value from a node.
    SPP_ATTR_NODISCARD auto AsFloat() const -> llvm::APFloat const* {
      auto const *const value = Kind == Part::Value ? get_if<FloatValue>(&Val) : nullptr;
      return value != nullptr ? &value->Value : nullptr;
    }

    /// The reverse boolean creator - extract the boolean value from a node.
    SPP_ATTR_NODISCARD auto AsBool() const -> bool const* {
      return Kind == Part::Value ? get_if<bool>(&Val) : nullptr;
    }

    /// Whether this node or any node below it satisfies "pred", parents before
    /// their parts.
    SPP_ATTR_NODISCARD auto Any(FuncRef<bool(CompKey const &)> pred) const -> bool {
      return pred(*this) or genex::any_of(Kids, [&pred](CompKey const *kid) { return kid->Any(pred); });
    }

    /// Two nodes are one identity exactly when they are the same tree: this is
    /// what interning compares, so it is what makes a "CompId" injective (the
    /// hash below only has to spread the nodes, never tell them apart). The
    /// parts are interned, so the same parts are the same pointers.
    auto operator==(CompKey const &that) const -> bool {
      return Kind == that.Kind and Text == that.Text and Op == that.Op and Words == that.Words
        and ParamId == that.ParamId and Kids == that.Kids and Type == that.Type and Types == that.Types
        and IsUnread == that.IsUnread and Name == that.Name and Val == that.Val;
    }
  };

  /// A "comp id" is a pointer to an interned comp key, representing an interned
  /// comp value, as a "type id" is a pointer to an interned type key: the same
  /// id for the same value, meaningful within one compilation.
  SPP_EXP_CLS using CompId = CompKey const*;

  /// A node's hash, for interning ("InternCompKey"): its parts by their
  /// interned pointers, and a number by its own hash. It ends with "Hash"'s own
  /// mix, so the sets it is used in need not mix it again.
  SPP_EXP_CLS struct CompKeyHash {
    using is_avalanching = void;

    auto operator()(CompKey const &node) const noexcept -> std::uint64_t {
      auto h = static_cast<std::uint64_t>(node.Kind);
      const auto mix = [&h](const std::uint64_t x) { h = (h ^ x) * 0x100000001b3ull; };
      mix(Hash<StrView>()(node.Text));
      mix(static_cast<std::uint64_t>(node.Op));
      for (const auto word : node.Words) { mix(word); }
      mix(node.ParamId);
      mix(node.Type);
      for (const auto type : node.Types) { mix(type); }
      mix(static_cast<std::uint64_t>(node.Name));
      mix(node.Val.index());
      if (const auto value = node.AsInt(); value != nullptr) {
        mix(value->getBitWidth());
        for (auto i = 0u; i < value->getNumWords(); ++i) { mix(value->getRawData()[i]); }
      }
      if (const auto value = node.AsFloat(); value != nullptr) {
        const auto bits = value->bitcastToAPInt();
        for (auto i = 0u; i < bits.getNumWords(); ++i) { mix(bits.getRawData()[i]); }
      }
      if (const auto value = node.AsBool(); value != nullptr) { mix(*value ? 2 : 1); }
      for (auto const *kid : node.Kids) { mix(reinterpret_cast<std::uintptr_t>(kid)); }
      return Hash<std::uint64_t>()(h);
    }
  };

  /// Every comp key interned so far: a "CompId" is the address of one. Kept
  /// until "ClearCompIds".
  SPP_EXP_FUN inline auto InternedCompKeys() -> StableSet<CompKey, CompKeyHash>& {
    static auto interned = StableSet<CompKey, CompKeyHash>();
    return interned;
  }

  /// The one canonical node equal to "node" by hash. Its parts must be interned
  /// already. This says "given this comp key, if an interned one is already
  /// equal, use this interned version". A new node's derived summaries
  /// ("Named", "HasSelf", "HasUnread") are filled from its parts.
  SPP_EXP_FUN auto InternCompKey(CompKey &&node) -> CompId;

  /// A lightweight comp-time evaluation, where a number of operations are
  /// computable in isolation. Allows for A[1 + 2] to be the same type as A[3]
  /// etc.
  SPP_EXP_FUN auto FoldCompValues(
    spp::lex::SppTokenType op, CompKey const &lhs, CompKey const &rhs) -> Opt<CompKey>;

  /// The operation "op" on two identities: one value when both are values, folded ("FoldCompValues") or evaluated
  /// ("comp_generics::EvaluateOperation"), else kept as the operation ("CompKey::OfOp").
  SPP_EXP_FUN auto FoldOrOp(
    spp::lex::SppTokenType op, CompId lhs, CompId rhs) -> CompKey;

  /// The parameters an identity names, as the type version: its comp parameters
  /// ("Param" parts) and those of the types it names constants through, by
  /// "ParamId", in order; none inside an opaque spelling, which names nothing by
  /// identity.
  SPP_EXP_FUN auto ParamsNamedBy(CompId id) -> TypeIdParams const&;

  /// A comp pack's list ("CompKey::OfPack") of "elems", as "PackIdOf" a type
  /// pack's: an element that is a bound pack is spliced in. Null if an element
  /// does not key.
  SPP_EXP_FUN auto CompPackIdOf(Vec<CompId> const &elems) -> CompId;

  /// Whether an identity is a value all the way down: a value, or a pack of
  /// comp values (recursive check). Anything naming a comp parameter, a
  /// constant through a type, or something opaque, or an operation that does
  /// not fold ("1 / 0"), is not.
  SPP_EXP_FUN auto IsValueCompId(CompId id) -> bool;

  /// Whether "id" is a comp pack's list ("CompKey::OfPack"), as "IsPackTypeId" is
  /// for a type pack's.
  SPP_EXP_FUN auto IsPackCompId(CompId id) -> bool;

  /// The element at "index" of a comp pack's list, a tuple or an array ("ws.0" with "ws" bound to "(1_u32, 2_u32)");
  /// null for anything else or past its end. An index of an identity with no elements yet (a template's "ws") is the
  /// operation "." ("CompKey::OfOp", its index a "uz" value), which substitution reads through once it has them.
  SPP_EXP_FUN auto CompElementOf(CompId of, std::uint64_t index) -> CompId;

  /// The integer value an identity is, as a "u64" ("numbers::ApIntToU64"): nothing
  /// for no identity, one that is not an integer value, or one out of range.
  /// How a comp argument such as "Arr"'s "n" is read as a count.
  SPP_EXP_FUN auto U64Of(CompId id) -> Opt<std::uint64_t>;

  /// "IsConcreteTypeId" for a comp value: it names no parameter and no "Self",
  /// which reaches a comp value only as the owner of a constant ("Self::n"). As
  /// for a type, a part that did not resolve is not counted against it
  /// ("IsClosedCompId" does, through "IsReadableCompId").
  SPP_EXP_FUN auto IsConcreteCompId(CompId id) -> bool;

  /// Whether a comp value names no constant through a type that cannot be read
  /// yet (an unresolved owner, or a closed one whose constant
  /// "comp_generics::FindCompMemberId" cannot reach yet) - the part
  /// "PushCompPart" marks a key unresolved for. Such a value keys differently
  /// once the constant can be read, so it is not settled; parameters are
  /// allowed.
  SPP_EXP_FUN auto IsReadableCompId(CompId id) -> bool;

  /// "IsClosedTypeId" for a comp value: concrete ("IsConcreteCompId") and
  /// readable ("IsReadableCompId").
  SPP_EXP_FUN auto IsClosedCompId(CompId id) -> bool;

  /// Forget every interned comp key, as "ClearTypeIds" does the type keys:
  /// called once a compile is freed.
  SPP_EXP_FUN auto ClearCompIds() -> void;
}
