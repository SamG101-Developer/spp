module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.type_statement_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.aliases;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.self_type;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.annotation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.ice;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, AliasInfo);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, ScopePositionGuard);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::TypeStatementAst::TypeStatementAst(
  decltype(Annotations) &&annotations,
  decltype(TokType) &&tok_type,
  decltype(NewType) new_type,
  decltype(GnParamGroup) &&generic_param_group,
  decltype(TokAssign) &&tok_assign,
  decltype(OldType) old_type) :
  Annotations(std::move(annotations)),
  TokType(std::move(tok_type)),
  NewType(std::move(new_type)),
  GnParamGroup(std::move(generic_param_group)),
  TokAssign(std::move(tok_assign)),
  OldType(std::move(old_type)),
  _Generated(false),
  _FromUseStatement(false),
  _AliasSymbol(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokType, lex::SppTokenType::KW_TYPE, "type");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnParamGroup);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokAssign, lex::SppTokenType::TK_ASSIGN, "=");
  Source.OriginalOldType = AstClone(OldType);
}

spp::asts::TypeStatementAst::~TypeStatementAst() {
}

auto spp::asts::TypeStatementAst::PosStart() const -> std::size_t {
  // Use the "type" token.
  return TokType->PosStart();
}

auto spp::asts::TypeStatementAst::PosEnd() const -> std::size_t {
  // Use the old type.
  return Source.OriginalOldType->PosEnd();
}

auto spp::asts::TypeStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<TypeStatementAst>(
    AstCloneVec(Annotations),
    AstClone(TokType),
    NewType,
    AstClone(GnParamGroup),
    AstClone(TokAssign),
    OldType);
  ast->_Ctx = _Ctx;
  ast->_Scope = _Scope;
  ast->_FromUseStatement = _FromUseStatement;
  ast->Visibility = Visibility;
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::TypeStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokType).append(" ");
  SPP_STRING_APPEND(NewType);
  SPP_STRING_APPEND(GnParamGroup).append(" ");
  SPP_STRING_APPEND(TokAssign).append(" ");
  SPP_STRING_APPEND(OldType);
  SPP_STRING_END;
}

auto spp::asts::TypeStatementAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Pre-process the annotations.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->Stage1_PreProcess(*this); }
}

auto spp::asts::TypeStatementAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Run top level scope generation for the annotations.
  IMPORT_UTILS;
  for (auto const &a : Annotations) { a->Stage2_GenTopLvlScopes(sm, meta); }

  // The new name carries no convention ("type &X = .." is no alias). Read as written, not resolved: the name is being
  // declared, so resolving it finds whatever else has it - another alias of that name (the prelude's "Vec" beside the
  // author's), whose target an instance cannot be keyed yet at this stage. The clash itself is reported just below
  // ("AddTypeSymbolCheckConflict", "the prelude already imports ..").
  RaiseIf<SppSecondClassBorrowViolationError>(
    NewType->GetConvention() != nullptr, ERR_ARGS(*this, *NewType, "type statement new type"));

  // Create the type symbol for this type, that will point to the old type.
  _AliasSymbol = MakeShared<TypeSymbol>(
    NewType, nullptr, nullptr, sm.CurrentScope, TypeKind::Alias);
  _AliasSymbol->Alias = MakeShared<AliasInfo>();
  _AliasSymbol->Alias->Written = OldType;
  // Seeded with the written type, and refined in stage 3 once the chain behind it has been followed. It is never
  // null, because analysing the target is itself what reads it: naming an alias asks the symbol what it resolves to,
  // and that happens while this alias is still being resolved.
  _AliasSymbol->Alias->Resolved = OldType;
  _AliasSymbol->Alias->Params = GnParamGroup;
  _AliasSymbol->Alias->IsFromUseStmt = _FromUseStatement;
  _AliasSymbol->Alias->Stmt = this;
  sm.CurrentScope->AddTypeSymbolCheckConflict(_AliasSymbol);

  // Create a new scope for the type statement.
  auto scope_name = ScopeBlockName::FromParts(
    "type-stmt", {NewType.get()}, PosStart());
  sm.CreateAndMoveIntoNewScope(std::move(scope_name), *this);
  _AliasSymbol->Alias->WrittenIn = sm.CurrentScope;

  Ast::Stage2_GenTopLvlScopes(sm, meta);
  GnParamGroup->Stage2_GenTopLvlScopes(sm, meta);
  sm.MoveOutOfCurrentScope();

  _Generated = true;
}

auto spp::asts::TypeStatementAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Skip the class scope, and enter the type statement scope.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  _ReadTarget(sm, meta);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::ReadTargetEarly(
  TypeSymbol const &alias, ScopeManager const &sm, CompilerMetaData &meta) -> void {
  // Read from a clean context, where this statement is written, as "ResolveTargetEarly" resolves it.
  if (_IsTargetRead or &alias != _AliasSymbol.get()) { return; }
  auto tm = sm.NewManagerAt(FromPtr(_Scope));
  const auto _meta_guard = MetaGuard(meta);
  meta.ResetContext();
  _ReadTarget(tm, meta);
}

auto spp::asts::TypeStatementAst::_ReadTarget(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Once, at stage 3 or earlier on demand ("ReadTargetEarly"); marked first, so an alias cycle reaching it again finds
  // it under way, and is rejected by the cycle check.
  IMPORT_UTILS;
  if (_IsTargetRead) { return; }
  _IsTargetRead = true;

  // "Self" is the enclosing sup's type. This stage comes before that name is qualified, so the "Self" symbol is only a
  // provisional one naming the template ("Box"), and an alias of that is of a generic missing its arguments - "T" is
  // then never inferred, or is filled a second time per instance. The sup's name as written ("Box[T]") carries them,
  // bound to the sup's own parameters.
  // Todo: an alias of the sup's own generic class still resolves wrongly in that sup, "Self" or written out: "Box[T]"
  //  leaves "T" uninferred (E72) and "Vec[Box[T]]" becomes "Vec[Box[Box[S32]]]" - SupTypeStatementAstGenericSelfClass,
  //  TestSelfTypePositionsGeneric.test_valid_self_{as_a_type_alias_target,in_a_type_alias_generic_argument}.
  auto *const enclosing = sm.CurrentScope->Parent != nullptr ? sm.CurrentScope->Parent->AstNode : nullptr;
  const auto sup_name = analyse::utils::sup_blocks::IsSupBlock(FromPtr(enclosing)) ? AstName(*enclosing) : nullptr;
  OldType = TypeAst::WithSourceSpanOf(sup_name != nullptr and not sup_name->LastTypePart()->GnArgGroup->Args.empty()
    ? self_type::SubstituteSelf(*OldType, FromPtr(sup_name.get()), *sm.CurrentScope)
    : self_type::SubstituteSelf(*OldType, FromPtr(sm.CurrentScope->FindEnclosingSelfType().get()), *sm.CurrentScope),
    *OldType);

  // An alias names a type, and a borrow is not one a type can be: it is second class, so it cannot be what a name
  // stands for any more than it can be an attribute or a variant member. The new type is checked at stage 2, where
  // nothing is loaded yet; the old type has to wait until here, because it is a type expression to resolve rather
  // than a name to declare.
  common_errors::RequireNotBorrowed(*OldType, *this, "type statement old type", sm, false);

  // Check the "old type" exists (non-generic).
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.SkipTypeAnalysisGnChecks = true;
    OldType->WithoutGns()->Stage7_AnalyseSemantics(sm, meta);
  }

  // Recursively discover the actual type being mapped to.
  auto [mapped_old_type, attach_generics, tracking_scope, final_sym] = aliases::StatementTarget(
    *this, _FromUseStatement, *sm.CurrentScope->Parent, sm, meta);
  _AliasSymbol->LinkTo(*final_sym);
  _AliasSymbol->Alias->Resolved = mapped_old_type;
  _AliasSymbol->Alias->TrackingScope = tracking_scope;

  // Its names record what they mean here now, so the target reads the same from wherever it is read before this
  // statement's own resolution flattens it (an earlier declaration's stage 4 can instantiate the alias first).
  type_resolution::StampTypeParts(*mapped_old_type, *sm.CurrentScope);

  // An alias of "!" is "!" too, so its own name carries the
  // never flag, as the class's does.
  if (mapped_old_type->IsNeverType()) { NewType->MarkNeverType(); }

  if (attach_generics != nullptr and not attach_generics->Params.empty()) {
    GnParamGroup = attach_generics;
    GnParamGroup->Stage2_GenTopLvlScopes(sm, meta);
    _AliasSymbol->Alias->Params = GnParamGroup;
    _AliasSymbol->Alias->IsParamsFromTarget = true;
  }
}

auto spp::asts::TypeStatementAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Skip the class scope, and enter the type statement scope.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  for (auto const &a : Annotations) { a->Stage4_ResolveDeclarations(sm, meta); }
  _ResolveTarget(sm, meta);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::ResolveTargetEarly(
  TypeSymbol const &alias, ScopeManager const &sm, CompilerMetaData &meta) -> void {
  // Read from a clean context, where this statement is written: whatever was being analysed when the binding was made
  // is not what the target is read in.
  if (_IsTargetResolved or &alias != _AliasSymbol.get()) { return; }
  auto tm = sm.NewManagerAt(FromPtr(_Scope));
  const auto _meta_guard = MetaGuard(meta);
  meta.ResetContext();
  _ResolveTarget(tm, meta);
}

auto spp::asts::TypeStatementAst::_ResolveTarget(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Once, at stage 4 or earlier on demand ("ResolveTargetEarly"); marked first, so a request for it during its own
  // resolution finds it under way and binds as it would have before (to the alias, waiting).
  IMPORT_UTILS;
  if (_IsTargetResolved) { return; }
  _IsTargetResolved = true;

  // The resolved target is what every reader of this alias means by it, so it is what gets qualified and analysed
  // here. What the source wrote stays in "OldType", untouched.
  auto const &alias = *_AliasSymbol->Alias;

  // Add the "Self" symbol into the scope, mirroring class/sup prototype logic.
  self_type::AddSelfTypeSymbol(
    *sm.CurrentScope, FromPtr(_AliasSymbol->LinkedScope), NewType->PosStart());

  // Get the resolved type's symbol, without generics.
  const auto stripped_old_sym = sm.CurrentScope->FindHeadSymbol(*alias.Resolved);
  if (not stripped_old_sym->IsGn()) {
    auto tm = sm.NewManagerAt(FromPtr(alias.TrackingScope));
    GnParamGroup->Stage4_ResolveDeclarations(alias.IsParamsFromTarget ? tm : sm, meta);
    // Recorded and analysed where its names were written - this statement's scope, not where the target class was
    // found, whose own parameters its spelling could name ("type Mine = Vec[A]" read in "Vec").
    type_resolution::StampTypeParts(*alias.Resolved, *sm.CurrentScope);
    alias.Resolved->Stage7_AnalyseSemantics(sm, meta);

    // Then flattened by identity: an alias of an alias ("B[X]") keys as the class it ends at ("Vec[T=X]"), which is
    // what every reader of the target expects - the class's own arguments, by its own parameters' names.
    if (const auto target = sm.CurrentScope->TypeIdOf(*alias.Resolved); target != nullptr) {
      if (auto flat = sm.CurrentScope->TypeAstOf(target); flat != nullptr) {
        // As its class's own name is: no written spelling of its own, which errors would show beside it ("aka").
        _AliasSymbol->Alias->Resolved = std::move(flat);
        alias.Resolved->Stage7_AnalyseSemantics(sm, meta);
      }
    }

    const auto old_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(alias.Resolved.get()));

    // The target means what it resolved to here from wherever the alias is read, as a class's own name does
    // ("TypeSymbol::FqName"), rather than whatever its spelling names there.
    type_resolution::StampType(*alias.Resolved, *old_sym);
    _AliasSymbol->LinkTo(*old_sym);
  }
}

auto spp::asts::TypeStatementAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  for (auto const &a : Annotations) { a->Stage5_LoadSupScopes(sm, meta); }

  // The alias symbol, and so its instances, read their visibility here, where the annotations set it: without, the
  // symbol keeps its constructor's default (public), whatever the annotation (an unannotated statement is private).
  if (_AliasSymbol != nullptr) { _AliasSymbol->VisibilityFrom = this; }

  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &) -> void {
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;
  for (auto const &a : Annotations) { a->Stage7_AnalyseSemantics(sm, meta); }

  // If this is a pre-generated AST (mod/sup context), skip any generation steps.
  if (_Generated) {
    sm.MoveToNextScope();
    SPP_ASSERT(sm.CurrentScope == _Scope);

    // Its own parameters are analysed here, as a class's are: their
    // defaults and constraints are checked where they are declared.
    // Ones taken from the target are the target's to analyse.
    if (not _AliasSymbol->Alias->IsParamsFromTarget) { GnParamGroup->Stage7_AnalyseSemantics(sm, meta); }

    auto const &resolved = _AliasSymbol->Alias->Resolved;
    resolved->Stage7_AnalyseSemantics(sm, meta);

    _IndexWrittenTarget(sm, meta);

    // Check visibility here specifically (almost always done in TypeIdentifierAst) because of the source type
    // auto expansion.
    const auto named_target_sym = sm.CurrentScope->FindHeadSymbol(*Source.OriginalOldType);
    if (named_target_sym != nullptr and named_target_sym->ScopeDefinedIn != nullptr) {
      visibility_utils::CheckModuleTypeVisibility(
        *named_target_sym, *Source.OriginalOldType, *named_target_sym->ScopeDefinedIn, sm, meta);
    }

    sm.MoveOutOfCurrentScope();
    return;
  }

  // Otherwise, run all generation steps.
  // Each stage starts from where the walk stands now.
  const auto start = sm.Position();
  const auto _meta_guard = MetaGuard(meta);
  const auto real_stage = meta.CurrentStage;

  meta.CurrentStage = spp::asts::meta::CompilerStage::kGenTopLvlScopes;
  Stage2_GenTopLvlScopes(sm, meta);

  sm.ReturnTo(start);
  meta.CurrentStage = spp::asts::meta::CompilerStage::kGenTopLvlAliases;
  Stage3_GenTopLvlAliases(sm, meta);

  sm.ReturnTo(start);
  meta.CurrentStage = real_stage;
  Stage4_ResolveDeclarations(sm, meta);
  _IndexWrittenTarget(sm, meta);
}

auto spp::asts::TypeStatementAst::_IndexWrittenTarget(
  ScopeManager &sm, CompilerMetaData &meta) const -> void {
  // The alias is analysed through rebuilt copies of its target, which are not what was written and so are not
  // recorded; without this, the target of a "type" or "use" statement has nothing to navigate from. The written
  // target is analysed as it was the first time, abstract types included (an alias may name one).
  // This is only for the index, so it never raises: the alias itself was checked through the rebuilt copies, and a
  // written target is not always a type on its own (a template named bare, "use std::option::Opt"). Resolving a
  // namespaced name also moves the scope walk to look it up, and this is not part of the walk, so it is put back.
  IMPORT_UTILS;
  if (not lsp::resolution_index::IsEnabled()) { return; }
  const auto _back = ScopePositionGuard(sm);
  try {
    Source.OriginalOldType->Stage7_AnalyseSemantics(sm, meta);
  }
  catch (SemanticError const &) {}
}

auto spp::asts::TypeStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &) -> void {
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &, codegen::LlvmCtx &) -> llvm::Value* {
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
  return nullptr;
}

auto spp::asts::TypeStatementAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &, codegen::LlvmCtx &) -> llvm::Value* {
  sm.MoveToNextScope();
  // SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
  return nullptr;
}

auto spp::asts::TypeStatementAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &) -> void {
  // A "type" statement in a "cmp" function's body has a scope of
  // its own, which the walk of the body steps over.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::TypeStatementAst::MarkFromUseStatement() -> void {
  _FromUseStatement = true;
}

SPP_MOD_END
