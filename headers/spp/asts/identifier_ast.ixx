module;
#include <spp/macros.hpp>

export module spp.asts.identifier_ast;
import spp.analyse.scopes.type_key;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.interner;
import spp.utils.types;
import llvm;
import std;

use_common(IdentifierAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::scopes, struct TypeRef);
use_alias(spp::analyse::scopes, CompId);

GCC_BUGZILLA_127341_VTABLE_TYPEINFO_MISSING
SPP_EXP_CLS struct spp::asts::IdentifierAst final :
  PrimaryExpressionAst,
  EnableLocalSharedFromThis<IdentifierAst> {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(IdentifierAst);

  Str Val;

  static auto FromType(TypeAst const &val) -> Unique<IdentifierAst>;

  explicit IdentifierAst(
    std::size_t pos,
    decltype(Val) val);

private:
  IdentifierAst(
    std::size_t pos,
    decltype(Val) val,
    utils::InternedId name_id);

public:
  static auto MappedFromTok(TokenAst const &tok, decltype(Val) val) -> Unique<IdentifierAst>;

  /// Span "written": a name made to stand for an expression as written
  /// ("expr_utils::HoistOnce") underlines that expression, not its own
  /// spelling.
  auto TakeSpanOf(Ast const &written) -> void;

  /// A name made from its interned id, at no position, without interning its text again.
  static auto OfNameId(utils::InternedId name_id) -> Unique<IdentifierAst>;

  ~IdentifierAst() override;

  auto operator<=>(IdentifierAst const &that) const -> Ordering;

  auto operator==(IdentifierAst const &that) const -> bool;

  auto operator==(ExpressionAst const &that) const -> bool;

  auto operator+(IdentifierAst const &that) const -> IdentifierAst;

  auto operator+(Str const &that) const -> IdentifierAst;

  SPP_ATTR_NODISCARD auto EqualsIdentifier(IdentifierAst const &) const -> Ordering override;

  SPP_ATTR_NODISCARD auto Equals(ExpressionAst const &other) const -> Ordering override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ToFnIdentifier() const -> Unique<IdentifierAst>;

  SPP_ATTR_NODISCARD auto AnkerlHash() const -> std::size_t override;

  SPP_ATTR_NODISCARD auto ExprParts() const -> Vec<IdentifierAst*> override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

  SPP_ATTR_NODISCARD auto ToView() const noexcept -> StrView;

  /// The identifier's name as an interned id. "Val" never
  /// changes once the node is built, so the id is assigned in
  /// the constructor and stands for the node's lifetime.
  /// Symbol tables key on this rather than on the string.
  SPP_ATTR_NODISCARD SPP_ATTR_ALWAYS_INLINE auto NameId() const noexcept
    -> utils::InternedId { return _NameId; }

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

  /// The comp generic parameter this name resolved to where it was
  /// written, by its identity (a "Param" comp id, "ParamCompId"),
  /// as "TypeAst::StampedTypeId" records a type; null for none. A
  /// lookup of it asks "Scope::FindBoundVarSymbolById" what that
  /// parameter means from the scope asking, instead of resolving
  /// the spelling again there - which would read a caller's "w" as
  /// a callee's parameter of that name.
  SPP_ATTR_NODISCARD auto StampedCompId() const noexcept -> CompId {
    return _StampedCompId;
  }

  /// Record the comp parameter this name resolved to; see
  /// "StampedCompId".
  auto StampCompId(const CompId id) const noexcept -> void {
    _StampedCompId = id;
  }

private:
  std::size_t _Pos;

  /// The raw tokens the token a mapped name came from covers
  /// ("MappedFromTok", "TakeSpanOf"), which "PosEnd" spans instead of the
  /// name's own length (a keyword is one raw token, whatever
  /// its length); 0 for a name spelt as written.
  std::size_t _ForTok = 0;

  utils::InternedId _NameId;

  mutable CompId _StampedCompId = nullptr;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::IdentifierAst)
