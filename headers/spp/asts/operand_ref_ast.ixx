module;
#include <spp/macros.hpp>

export module spp.asts.operand_ref_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(OperandRefAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);

/// An operand that is analysed already, where a second tree needs
/// it: "a.b()[i]" and the "index_ref" call it lowers to both hold
/// one, over the same "a.b()". Stage 7 does nothing here, and all
/// else is the operand's. "Ast::To" looks through it, so code
/// asking what kind of ast an operand is gets the operand.
SPP_EXP_CLS struct spp::asts::OperandRefAst final : ExpressionAst {
  SPP_AST_KEY_FUNCTIONS(OperandRefAst);

  /// The operand, held by every reference to it.
  Shared<ExpressionAst> Operand;

  /// The scope the operand was analysed in, if it is read from
  /// elsewhere: its type is asked for there, where the scopes it
  /// opened are. Null for an operand only read where it is written.
  Scope *AnalysedIn;

  /// The facts of an operand read from other bodies, which are its
  /// own ("CompilerMetaData::Facts"). Null for one that is part of
  /// the body reading it.
  Shared<BodyFacts> Facts;

  explicit OperandRefAst(
    decltype(Operand) operand,
    Scope *analysed_in = nullptr,
    Shared<BodyFacts> facts = nullptr);

  ~OperandRefAst() override;

  /// Hold "slot", just analysed, by reference, so that a clone of
  /// it is the same operand. A type is left as it is: it is only a
  /// name, and is looked up wherever it is read.
  static auto Share(Unique<ExpressionAst> &slot) -> void;
  static auto Share(Shared<ExpressionAst> &slot) -> void;

  /// As "Share", for a value analysed in "analysed_in", with "facts",
  /// and read from other scopes and bodies: a comp argument, which its
  /// type carries with it.
  static auto ShareFrom(
    Shared<ExpressionAst> &slot, Scope &analysed_in, Shared<BodyFacts> facts) -> void;

  SPP_ATTR_NODISCARD auto Referred() const -> Ast* override;

  SPP_ATTR_NODISCARD auto AnkerlHash() const -> std::size_t override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto Diverges(ScopeManager &sm, CompilerMetaData &meta) -> bool override;

  SPP_ATTR_NODISCARD auto Equals(ExpressionAst const &other) const -> Ordering override;

  SPP_ATTR_NODISCARD auto ExprParts() const -> Vec<IdentifierAst*> override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

private:
  /// A manager to ask the operand's type from ("AnalysedIn").
  SPP_ATTR_NODISCARD auto _ToAsk(ScopeManager const &sm) const -> ScopeManager;

  /// The facts to read the operand with: its own, else the reader's.
  SPP_ATTR_NODISCARD auto _FactsIn(CompilerMetaData const &meta) const -> BodyFacts*;
};
