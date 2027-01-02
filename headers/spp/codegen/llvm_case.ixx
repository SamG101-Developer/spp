module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_case;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::pattern_solver, struct MatchPlan);
use(spp::analyse::utils::pattern_solver, struct PatternCheck);
use(spp::asts, struct ExpressionAst);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::codegen, struct LlvmCtx);

/// The code a "case" and a destructure run on what they take apart: the
/// subject's slot, the pattern checks over it, and a destructure's hidden
/// temporary. What to check and bind is planned in analysis
/// ("pattern_solver", "case_utils", "destructure_utils"); this emits it.
namespace spp::codegen {
  /// Point the hidden borrow of a "case" subject (the plan's
  /// "Subject") at the subject's generated value "llvm_subject": a
  /// borrowed subject ("SubjectHeld") is an address already, and any
  /// other is stored in a slot of its own.
  SPP_EXP_FUN auto BindSubjectValue(
    analyse::utils::pattern_solver::MatchPlan const &plan, llvm::Value *llvm_subject,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Generate "checks" (one pattern's, from the plan) against the
  /// subject its hidden borrow points at, in order, each only once the
  /// ones before it hold: "true" when every one holds, and when there
  /// are none.
  SPP_EXP_FUN auto EmitPatternChecks(
    analyse::utils::pattern_solver::MatchPlan const &plan, Vec<analyse::utils::pattern_solver::PatternCheck> const &checks,
    analyse::scopes::ScopeManager &sm, asts::meta::CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Give a destructure's hidden temporary "temp" its own stack slot, and
  /// generate the value bound to it ("llvm_subject" if already generated, else
  /// "value") into it, once, before the expanded "let" statements index it.
  SPP_EXP_FUN auto EmitDestructureTemp(
    Shared<analyse::scopes::VariableSymbol> const &temp, llvm::Value *llvm_subject, Opt<asts::ExpressionAst&> value,
    analyse::scopes::ScopeManager &sm, asts::meta::CompilerMetaData &meta, LlvmCtx &ctx) -> void;
}
