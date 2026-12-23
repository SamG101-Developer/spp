module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.inner_scope_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.ret_statement_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.ice;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The name a member that is a "let" of one name declares: a
  /// lowering's "let $x = .." is read by the members after it, so
  /// its own statement does not end it.
  static auto OwnLetName(StatementAst const &member) -> IdentifierAst const*;

}

auto spp::asts::OwnLetName(
  StatementAst const &member) -> IdentifierAst const* {
  auto const *const let = member.To<LetStatementInitializedAst>();
  if (let == nullptr) { return nullptr; }
  auto const *const var = let->Var->To<LocalVariableSingleIdentifierAst>();
  return var != nullptr ? var->Name.get() : nullptr;
}

SPP_MOD_BEGIN
auto spp::asts::InnerScopeExpressionAst::NewEmpty() -> Unique<InnerScopeExpressionAst> {
  // Empty AST.
  return MakeUnique<InnerScopeExpressionAst>(
    nullptr, decltype(Members)(), nullptr);
}

spp::asts::InnerScopeExpressionAst::InnerScopeExpressionAst(
  decltype(TokL) &&tok_l,
  decltype(Members) &&members,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Members(std::move(members)),
  TokR(std::move(tok_r)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_CURLY_BRACE, "{");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_CURLY_BRACE, "}");
}

spp::asts::InnerScopeExpressionAst::~InnerScopeExpressionAst() = default;

auto spp::asts::InnerScopeExpressionAst::PosStart() const -> std::size_t {
  // Use the "{" token.
  return TokL != nullptr ? TokL->PosStart() : Members.empty() ? 0 : Members.front()->PosStart();
}

auto spp::asts::InnerScopeExpressionAst::PosEnd() const -> std::size_t {
  // Use the "}" token.
  return TokR != nullptr ? TokR->PosEnd() : Members.empty() ? 0 : Members.back()->PosEnd();
}

auto spp::asts::InnerScopeExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto i = MakeUnique<InnerScopeExpressionAst>(
    AstClone(TokL),
    AstCloneVec(Members),
    AstClone(TokR));
  i->_Scope = _Scope;
  i->_BoundOnEntry = _BoundOnEntry;
  i->_DropsDiscarded = _DropsDiscarded;
  i->_Drops = _Drops;
  i->ValueDiscarded = ValueDiscarded;
  i->IsOperand = IsOperand;
  return i;
}

auto spp::asts::InnerScopeExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("{");
  SPP_STRING_APPEND_RAW(not Members.empty() ? "\n" : "");
  SPP_STRING_EXTEND(Members, "\n");
  SPP_STRING_APPEND_RAW(not Members.empty() ? "\n" : "");
  SPP_STRING_APPEND_RAW("}");
  SPP_STRING_END;
}

auto spp::asts::InnerScopeExpressionAst::DiscardsFinalMember() const -> bool {
  // A block's value is its final statement, handed to whoever
  // wrote the block.
  return false;
}

auto spp::asts::InnerScopeExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Create a scope for the InnerScopeAst node.
  auto scope_name = ScopeBlockName::FromParts(
    "inner-scope-expression", {}, PosStart());
  sm.CreateAndMoveIntoNewScope(std::move(scope_name), *this);
  _Scope = sm.CurrentScope;
  sm.CurrentScope->IsOperandScope = IsOperand;
  sm.CurrentScope->DeclareBoundWhenTrue(_BoundOnEntry);

  // Analyse the members of the inner scope. Only the final one
  // is the block's value, so only it sees what the block is
  // being assigned to; a "case" statement before it would be
  // checked against that type otherwise.
  for (auto const &[i, x] : this->Members | genex::views::enumerate) {
    if (i + 1 < Members.size() or DiscardsFinalMember()) { expr_utils::MarkValueDiscarded(*x); }
    if (i + 1 == Members.size()) {
      x->Stage7_AnalyseSemantics(sm, meta);
      continue;
    }
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    x->Stage7_AnalyseSemantics(sm, meta);

    // Nothing may follow a statement that never finishes. Checked
    // before the next statement is analysed, so the dead code is
    // reported rather than whatever else is wrong with it.
    RaiseIf<SppUnreachableCodeError>(x->Diverges(sm, meta), ERR_ARGS(*x, *Members[i + 1]));
  }

  // Every statement but the last has its value discarded; the last
  // one is what this scope hands out, so whether it is discarded is
  // decided by whoever receives it. A function body is the case
  // where nobody does, which "DiscardsFinalMember" reports.
  if (not Members.empty()) {
    const auto discarded = DiscardsFinalMember() ? Members.size() : Members.size() - 1;
    for (auto i = 0uz; i < discarded; ++i) { expr_utils::DiscardValue(*this, i, sm, meta); }
  }

  // What can be written in this block - a function's body among
  // them - for an editor offering names.
  if (lsp::resolution_index::IsEnabled()) {
    lsp::resolution_index::RecordScopeOf(*this, sm);
  }

  sm.MoveOutOfCurrentScope();
}

auto spp::asts::InnerScopeExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // Move into the next scope.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.CurrentScope->DeclareBoundWhenTrue(_BoundOnEntry);

  // Check the memory of each member. The hidden temporaries a
  // statement made end with it.
  _Drops.StatementTemporaries.assign(Members.size(), {});
  for (auto const &[i, m] : Members | genex::views::enumerate) {
    const auto statement = drop_utils::TemporaryRegion(*sm.CurrentScope);
    // Only the final member is the block's value, so only it sees what the block is assigned to, as in stages 7
    // and 11: a statement before it is not moved into the target ("ret", a "let").
    {
      const auto _meta_guard = MetaGuard(meta);
      if (i + 1 < Members.size()) { meta.ClearAssignmentTarget(); }
      m->Stage8_CheckMemory(sm, meta);
    }
    _Drops.StatementTemporaries[i] = statement.End(*m, sm, meta, FromPtr(OwnLetName(*m)));
  }

  // The final statement is the scope's value, so unless nothing
  // receives it, it leaves the scope here - and leaving is a
  // move out of whatever named it. "AssignmentTarget" is only
  // set for an assignment, so gating on it missed every other
  // way a scope's value gets used: a "ret case ... { .. x }"
  // never recorded the move of "x", which then read as a value
  // still owned at the closing brace even though it had just
  // been returned.
  if (not Members.empty() and not DiscardsFinalMember() and not ValueDiscarded) {
    if (const auto expr_member = FinalMember()->template To<ExpressionAst>(); expr_member != nullptr) {
      const auto move = meta.AssignmentTarget != nullptr
        ? static_cast<Ast const*>(meta.AssignmentTarget.get())
        : static_cast<Ast const*>(TokR.get());
      mem_utils::ValidateSymbolMemory(*expr_member, *move, sm, meta);
    }
  }

  // What this scope still owns at its end is dropped there. Read
  // after the members, so a value the last statement took is gone.
  if (not Diverges(sm, meta)) {
    _Drops.End = drop_utils::EndRegion(
      *sm.CurrentScope, TokR != nullptr ? *static_cast<Ast const*>(TokR.get()) : *this, sm, meta);
  }

  // At the end of a scope, every symbol declared *in* this
  // scope dies, so the loans it holds end with it ("let h:
  // Gen[..]" further out, then "{ h = c(&p) }", carries its
  // borrow on).
  drop_utils::ReleaseOwnedLoans(*sm.CurrentScope);

  sm.MoveOutOfCurrentScope();
}

auto spp::asts::InnerScopeExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Add all the expressions/statements into the current scope.
  sm.MoveToNextScope();
  // SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.CurrentScope->DeclareBoundWhenTrue(_BoundOnEntry);

  // Nothing has been reached in this scope yet. Reset on entry
  // rather than left from a previous walk, because a generic
  // base and its instantiations share this scope object across
  // separate codegen passes, and a deferred block is generated
  // once for each exit that runs it.

  // The block's own lexical block, so its variables show only
  // inside it, and one shadowing an outer one in its place.
  codegen::EnterDebugBlock(ctx, PosStart());

  // A statement's value is either bound or "Void", and a local
  // is either moved on or taken apart, because stage 8 rejects
  // anything else. So a scope leaves nothing behind to destroy,
  // and none is emitted here.
  // Only the final member is the scope's value, so only it is
  // generated towards what the scope is assigned to (as in
  // stage 7).
  auto ret_val = Members.empty() ? codegen::VoidStructValue(ctx) : static_cast<llvm::Value*>(nullptr);
  for (auto const &[i, m] : this->Members | genex::views::enumerate) {
    // Each member at its own line, for the debug info.
    codegen::SetDebugLocation(ctx, m->PosStart());
    static const auto no_drops = Vec<analyse::utils::drop_utils::OwnedValue>();
    auto const &statement_drops = i < _Drops.StatementTemporaries.size() ? _Drops.StatementTemporaries[i] : no_drops;
    const auto temporaries = codegen::TemporaryDepth(ctx);
    const auto end_statement = [&] {
      codegen::EndTemporaryRegion(temporaries, *sm.CurrentScope, statement_drops, *m, sm, meta, ctx);
    };
    const auto drop_discarded = [&](llvm::Value *val) {
      if (val == nullptr or i >= _DropsDiscarded.size() or not _DropsDiscarded[i]) { return val; }
      const auto ref = m->To<ExpressionAst>()->InferTypeRef(sm, meta).WithoutConvention();
      const auto slot = codegen::LlvmEntrySpill(val, "discarded", ctx);
      codegen::EmitDrop(ref, slot, sm, meta, ctx);
      return static_cast<llvm::Value*>(nullptr);
    };
    if (i + 1 == Members.size()) {
      ret_val = drop_discarded(m->Stage11_CodeGen(sm, meta, ctx));
      end_statement();

      // A final member that leaves no value (a statement, a "case" or loop with
      // none) makes the block "Void" (stage 7 types it so): its value is the one
      // "Void" value. Not after a member that never finishes, which leaves nothing.
      if (ret_val == nullptr and not ctx.Builder.GetInsertBlock()->hasTerminator()) {
        ret_val = codegen::VoidStructValue(ctx);
      }
      continue;
    }
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    meta.LlvmAssignmentTarget = nullptr;
    ignore = drop_discarded(m->Stage11_CodeGen(sm, meta, ctx));
    end_statement();

    // Nothing after a member that never finishes is reachable,
    // so none of it is generated, and the walk steps over the
    // scopes it holds. Stage 7 rejects such code as written
    // (E28), so this is only met where codegen reads a member
    // differently: a "gen" in a lowered "GenOnce" is its return.
    if (m->Diverges(sm, meta)) {
      sm.SkipSubtree(*sm.CurrentScope);
      break;
    }
  }

  // Whatever this scope deferred runs as it is left, after
  // the value it hands out has been produced.
  codegen::EmitScopeExit(*sm.CurrentScope->Parent, sm, meta, ctx);
  codegen::EmitOwnedDrops(*sm.CurrentScope, _Drops.End, *this, sm, meta, ctx);

  // Exit the scope.
  codegen::LeaveDebugBlock(ctx);
  sm.MoveOutOfCurrentScope();

  if (ret_val and meta.LlvmAssignmentTarget) {
    ctx.Builder.CreateStore(ret_val, meta.LlvmAssignmentTarget);
    return ret_val;
  }
  return ret_val;
}

auto spp::asts::InnerScopeExpressionAst::SetBoundOnEntry(
  Vec<Shared<VariableSymbol>> bound) -> void {
  _BoundOnEntry = std::move(bound);
}

auto spp::asts::InnerScopeExpressionAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Comptime resolve each member of the inner scope.
  sm.MoveToNextScope();
  sm.CurrentScope->DeclareBoundWhenTrue(_BoundOnEntry);
  for (auto const &m : this->Members) {
    m->EvaluateCompTime(sm, meta);
    if (meta.CompTimeReturned) { break; }
  }

  // A "Void" block's value is "Void()", its one value: an empty one, or one ending in a statement, sets none, and
  // whatever its members left is not its value. One that returned gives the "ret"'s value instead.
  using analyse::utils::type_predicates::IsTypeVoid;
  if (not meta.CompTimeReturned and IsTypeVoid(InferTypeRef(sm, meta), *sm.CurrentScope)) {
    meta.CompTimeResult = MakeUnique<ObjectInitializerAst>(
      InferType(sm, meta), ObjectInitializerArgumentGroupAst::NewEmpty());
  }

  // Exit the scope.
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::InnerScopeExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // If there are any members, return the last member's
  // inferred type.
  if (not this->Members.empty()) {
    auto tm = sm.NewManagerAt(FromPtr(GetAstScope()));
    return this->Members.back()->InferType(tm, meta);
  }

  // Otherwise, return the void type.
  return generate::common_types_precompiled::VoidAt(PosStart());
}

auto spp::asts::InnerScopeExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  if (not this->Members.empty()) {
    auto tm = sm.NewManagerAt(FromPtr(GetAstScope()));
    return this->Members.back()->InferTypeRef(tm, meta);
  }
  return TypeRef::Of(*generate::common_types_precompiled::VOID, *sm.CurrentScope);
}

auto spp::asts::InnerScopeExpressionAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  // Read in the block's own scope. Its type alone misses a
  // trailing "let" bound to a "!" value, which is typed "Void".
  // Any member, not only the last: elsewhere nothing may follow
  // one that diverges (E28), but in a "GenOnce" statements may
  // follow its "gen", which is the return once it is lowered.
  auto tm = sm.NewManagerAt(FromPtr(GetAstScope()));
  return genex::any_of(Members, [&](auto const &m) { return m->Diverges(tm, meta); });
}

auto spp::asts::InnerScopeExpressionAst::FinalMember() const -> Ast* {
  return Members.empty() ? TokR->To<Ast>() : Members.back()->template To<Ast>();
}

auto spp::asts::InnerScopeExpressionAst::IsAllowedInDefault() const -> bool {
  // A block creates a scope, which a default cannot.
  // Banned for now.
  return false;
}

auto spp::asts::InnerScopeExpressionAst::SetDropsDiscarded(
  const std::size_t i) -> void {
  if (_DropsDiscarded.size() < Members.size()) { _DropsDiscarded.resize(Members.size(), false); }
  _DropsDiscarded[i] = true;
}

SPP_MOD_END
