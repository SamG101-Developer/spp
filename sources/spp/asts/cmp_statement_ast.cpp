module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.cmp_statement_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.asts.annotation_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.strings;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::analyse::utils::body_facts, BodyFacts);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CmpStatementAst::CmpStatementAst(
  decltype(Annotations) &&annotations,
  decltype(TokCmp) &&tok_cmp,
  decltype(Name) name,
  decltype(TokColon) &&tok_colon,
  Shared<TypeAst> type,
  decltype(TokAssign) &&tok_assign,
  Shared<ExpressionAst> value) :
  Annotations(std::move(annotations)),
  TokCmp(std::move(tok_cmp)),
  Name(std::move(name)),
  TokColon(std::move(tok_colon)),
  Type(std::move(type)),
  TokAssign(std::move(tok_assign)),
  Value(std::move(value)),
  _FromUseStatement(false),
  _AliasSymbol(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokCmp, lex::SppTokenType::KW_CMP, "cmp");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokColon, lex::SppTokenType::TK_COLON, ":");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokAssign, lex::SppTokenType::TK_ASSIGN, "=");
}

spp::asts::CmpStatementAst::~CmpStatementAst() = default;

auto spp::asts::CmpStatementAst::PosStart() const -> std::size_t {
  // Use the name.
  return TokCmp->PosStart();
}

auto spp::asts::CmpStatementAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Value.Written->PosEnd();
}

auto spp::asts::CmpStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<CmpStatementAst>(
    AstCloneVec(Annotations),
    AstClone(TokCmp),
    AstClone(Name),
    AstClone(TokColon),
    Type.Written,
    AstClone(TokAssign),
    Value.Written);
  ast->Type = Type.Clone();
  ast->Value = Value.Clone();
  ast->Visibility = Visibility;
  ast->_Ctx = _Ctx;
  ast->_FromUseStatement = _FromUseStatement;
  if (_TypePart.IsDone()) { ast->_TypePart = _TypePart; }
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::CmpStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokCmp).append(" ");
  SPP_STRING_APPEND(Name);
  SPP_STRING_APPEND(TokColon).append(" ");
  SPP_STRING_APPEND(Type.Written).append(" ");
  SPP_STRING_APPEND(TokAssign).append(" ");
  SPP_STRING_APPEND(Value.Written);
  SPP_STRING_END;
}

auto spp::asts::CmpStatementAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // No pre-processing needed for cmp statements.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->Stage1_PreProcess(*this); }
}

auto spp::asts::CmpStatementAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Create a symbol for this constant declaration, pin to
  // prevent moving. Add the symbol to the current scope,
  // not the new one for the cmp statement; needs to be
  // accessible from the module/sup block.
  // An import stands for what it names, and is only ever that.
  const auto kind = _FromUseStatement
    ? VariableKind::Import
    : Type.Written != nullptr and Type.Written->IsCompilerGeneratedType()
    ? VariableKind::FnMock
    : VariableKind::Constant;
  _AliasSymbol = MakeShared<VariableSymbol>(
    Name, Type.Written, sm.CurrentScope, kind);
  memory_state::StateOf(
    *sm.CurrentScope, *_AliasSymbol).InitializedBy(*this);
  _AliasSymbol->CompTimeValue = AstClone(Value.Get());
  _AliasSymbol->Stmt = this;
  // A function's mock reads its overloads' ("FunctionPrototypeAst").
  if (kind != VariableKind::FnMock) { _AliasSymbol->VisibilityFrom = this; }
  sm.CurrentScope->AddVarSymbolCheckConflict(_AliasSymbol);

  // Create a scope for the value. This provides a space for
  // the rhs expression to be placed into; it could be a "case"
  // expression for example. Make a uniform 1-scope for the
  // statement, like type statements get.
  auto scope_name = ScopeBlockName::FromParts(
    "cmp-stmt", {Name.get()}, PosStart());
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);
}

auto spp::asts::CmpStatementAst::AskType(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  // One that failed (in an editor's compile, which goes on) left no type to
  // read, so each reader raises the same again; it is reported once.
  if (_TypePart.HasFailed()) { _TypePart.PutOff(); }
  if (_TypePart.HasBegun()) { return; }
  _TypePart.Ask(
    site, FromPtr(_Scope), sm, meta, CompilerStage::kLoadSupScopes,
    [this](ScopeManager &own_sm, CompilerMetaData &own_meta) { _ResolveType(own_sm, own_meta); });
}

auto spp::asts::CmpStatementAst::_ResolveType(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  if (not _FromUseStatement) {
    // Todo: a class-typed "cmp" in a generic sup gets a global
    //  of the unbound "Unit[T=T]", which LLVM rejects as unsized
    //  SupCmpStatementGeneric.test_valid_class_typed_cmp_in_a_generic_sup.
    Type.Resolve(sm, meta);

    // A module's function has its mock named in full, for the modules that
    // read it. A method's is found through its type.
    if (_AliasSymbol->Kind == VariableKind::FnMock and _Scope->Parent == _Scope->GetParentModule()) {
      Type.ResolveAs(Type.In(*sm.CurrentScope).Symbol->FqName(false));
    }
    _AliasSymbol->Type = Type.Get();
    return;
  }

  // An import's type is the written type of what it names, read where that is
  // declared, so it is the same type from here, by identity, whatever this
  // module can spell.
  auto const &target = *_AliasSymbol->UseTarget();
  if (target.IsImport()) { _RaiseUnknownImport(sm); }
  target.Stmt->AskType(*Name, sm, meta);
  Type.ResolveAs(AstCloneShared(target.Type));
  _AliasSymbol->Type = Type.Get();
  Type.Analyse(sm, meta);
}

auto spp::asts::CmpStatementAst::_RaiseUnknownImport(
  ScopeManager const &sm) const -> void {
  // Suggest what the named namespace declares, if there is one.
  using namespace analyse::errors;
  auto alternatives = Vec<Str>();
  if (auto const *const ns = sm.CurrentScope->FindNsScope(*Value.Written->As<PostfixExpressionAst>()->Lhs)) {
    for (auto const *const sym : ns->GetAllVarSymbols(true)) {
      if (*sym->Name != *Name) { alternatives.emplace_back(sym->Name->Val); }
    }
  }
  Raise<SppIdentifierUnknownError>(
    ERR_ARGS(*Value.Written, "constant variable", spp::utils::strings::ClosestMatch(Name->Val, alternatives)));
}

auto spp::asts::CmpStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  //
  for (auto const &a : Annotations) { a->Stage7_AnalyseSemantics(sm, meta); }

  _ValuePart.Reach(sm, [&] {
    const auto _scope_guard = sm.Enter(*this);
    _AnalyseValue(sm, meta);
  });
}

auto spp::asts::CmpStatementAst::AnalyseAhead(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  IMPORT_UTILS;
  if (not comp_generics::CanReadValues()) { return; }
  _ValuePart.Ask(
    site, FromPtr(_Scope), sm, meta, CompilerStage::kAnalyseSemantics,
    [this](ScopeManager &own_sm, CompilerMetaData &own_meta) { _AnalyseValue(own_sm, own_meta); });
}

auto spp::asts::CmpStatementAst::Facts() const -> BodyFacts* {
  return _Facts.get();
}

auto spp::asts::CmpStatementAst::_AnalyseValue(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  _Facts = MakeUnique<body_facts::BodyFacts>();
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());

  // Analyse the type and value.
  AskType(*Name, sm, meta);
  Type.Analyse(sm, meta);
  {
    const auto _meta_guard = MetaGuard(meta);
    // Todo: Add this to unit tests.
    meta.ReturnTypeOverloadResolverType = MakeShared<TypeRef>(Type.In(*sm.CurrentScope));

    // The declared type is the value's target, as a "let"'s is: an
    // array literal takes its element type from it.
    meta.AssignmentTargetType = Type.Get();
    Value.Written->Stage7_AnalyseSemantics(sm, meta);
  }

  // Check the value's type is the same as the given type;
  // it is only spelled out for the error.
  if (not IsFromUseStatement() and not type_compare::Assignable(
    Type.In(*sm.CurrentScope), Value.Written->InferTypeRef(sm, meta),
    *sm.CurrentScope, *sm.CurrentScope)) {
    const auto inferred_type = Value.Written->InferType(sm, meta);
    Raise<SppTypeMismatchError>(ERR_ARGS(*Type.Written, *Type.Get(), *Value.Written, *inferred_type));
  }

  // The value is folded, and its symbol takes the result, for any
  // fold reading the constant from here on. One naming a parameter
  // of a generic "sup" block it is declared in ("cmp n: USize = k +
  // 1_uz") has no value until an instantiation binds it: it is kept
  // as written, and read where it is used ("comp_generics::
  // FindCompMemberId", the folded static access).
  const auto is_mock = Type.Get()->IsCompilerGeneratedType();
  if (not is_mock and not comp_generics::IsOpen(*Value.Written, *sm.CurrentScope)) {
    auto folded = comp_generics::EvaluateIn(*Value.Written, *sm.CurrentScope, sm, meta);

    // Use the hook to record information for the resolution and
    // completion plugin.
    lsp::resolution_index::RecordCompTimeValue(
      *Name, sm, meta, folded != nullptr ? folded->ToString() : Str());
    Value.Settle(std::move(folded));
  }
  if (not _FromUseStatement) {
    sm.CurrentScope->FindVarSymbol(FromPtr(Name.get()))->CompTimeValue = AstClone(Value.Get());
  }
}

auto spp::asts::CmpStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the memory of the type.
  IMPORT_UTILS;
  const auto _scope_guard = sm.Enter(*this);
  {
    // The value is checked as a body of its own, in a flow of its
    // own, as a function's is: its "case" branches and short-circuit
    // operands snapshot and join states, which needs a flow, and a
    // module-level statement is in no body's.
    const auto _flow = memory_state::BodyFlow(*sm.CurrentScope);
    const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());
    {
      // Evaluated at compile time: what the value makes never
      // exists at run time.
      const auto _meta_guard = MetaGuard(meta);
      meta.InCompTimeValue = true;
      Value.Written->Stage8_CheckMemory(sm, meta);
    }
    mem_utils::ValidateSymbolMemory(*Value.Written, *Value.Written, sm, meta);
  }
}

auto spp::asts::CmpStatementAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  const auto _scope_guard = sm.Enter(*this);
  GenerateGlobal(sm, meta, ctx);
  return nullptr;
}

auto spp::asts::CmpStatementAst::GenerateGlobal(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  IMPORT_UTILS;
  // A type with no layout ("T" in an uninstantiated "sup"
  // template) has no constant to emit, and neither has one only
  // written in terms of such a parameter ("Unit[T]"). Nor has a
  // value naming such a parameter ("k + 1_uz", Stage 7). The
  // use site folds the value instead.
  auto const &value = Value.Get();
  if (not type_predicates::IsTypeConcrete(*Type.Get(), *sm.CurrentScope)
    or (value != nullptr and comp_generics::IsOpen(*value, *sm.CurrentScope))) { return; }
  const auto llvm_type = codegen::GetLlvmTypeOf(Type.In(*sm.CurrentScope), ctx);
  SPP_ASSERT(llvm_type != nullptr);

  // Generate the value in a constant context. A "cmp" generic
  // parameter reaches here through a placeholder with no "Value"
  // of its own, so what it was bound to has to be read back
  // off the symbol the instantiation's own scope registered.
  ctx.InConstantContext = true;
  const auto var_sym = sm.CurrentScope->FindVarSymbol(FromPtr(Name.get()));
  const auto generic_val = value == nullptr ? var_sym->BoundCompVal() : nullptr;

  const auto _facts_guard = spp::utils::functions::ScopedAssign(
    meta.Facts, _Facts != nullptr ? _Facts.get() : meta.Facts);

  // A binding that is still a name stands for another parameter
  // rather than for a value, so there is nothing to emit for it.
  // The same test that decides an instantiation is not concrete.
  const auto bound_val = generic_val != nullptr and generic_val->To<IdentifierAst>() == nullptr
    ? generic_val
    : value != nullptr
    ? var_sym->CompTimeValue.get()
    : nullptr;

  // The true val derived for the cmp statement, for stage 11 LLVM
  // IR, is based off a few different flags. Either the cmp generic
  // needs evaluating again ("EvaluateCompTime"), or we can just use
  // the current "bound" value.
  const auto val = [&]() -> llvm::Value* {
    if (bound_val == nullptr) { return llvm::Constant::getNullValue(llvm_type); }

    // A value that is only a name ("cmp n: T = m" in a "sup" over a
    // "cmp m") names another constant, which may be a comp generic
    // with no storage at all - so it is folded, not generated.
    if (generic_val != nullptr or bound_val->To<IdentifierAst>() != nullptr) {
      auto tm = sm.NewManagerAt(FromPtr(sm.CurrentScope));
      bound_val->EvaluateCompTime(tm, meta);
      if (const auto folded = std::move(meta.CompTimeResult); folded != nullptr and folded->To<IdentifierAst>() ==
        nullptr) {
        return folded->Stage11_CodeGen(sm, meta, ctx);
      }

      // A name that does not fold here is a parameter not yet bound
      // (the "sup" block's own template), so there is nothing to emit.
      if (bound_val->To<IdentifierAst>() != nullptr) { return llvm::Constant::getNullValue(llvm_type); }
    }
    return bound_val->Stage11_CodeGen(sm, meta, ctx);
  }();

  // The value goes into the declared type as any slot's does
  // ("cmp x: Opt[S32] = Some(val=1)"). A constant variant comes
  // back laid out as the variant in another shape, so the global
  // takes that shape, and is read as the declared type.
  // The source is what was generated, the comp-time value, whose
  // type is settled; the value as written may not have been given
  // its target when it was first analysed. A comp generic parameter's
  // placeholder is its bound value ("true" into "Bool or S32"), likewise.
  const auto coerced_val = bound_val != nullptr
    ? codegen::CoerceToSlot(
      val, Type.In(*sm.CurrentScope), bound_val->InferTypeRef(sm, meta), sm, "cmp.coerce", ctx)
    : val;
  ctx.InConstantContext = false;

  // Create the global variable for the constant. LLVM renames one given a
  // name already taken, which would hide two constants mangling alike. Two
  // kinds share the global instead, as a second of one name is the same
  // constant: a comp generic parameter's placeholder (no scope of its own),
  // named by the bindings around it, its own value among them (two functions
  // with one parameter name and one binding); and a function's mock, which
  // holds nothing (one per "sup" block an overload is written in).
  const auto symbol = codegen::mangle::MangleCmpName(*sm.CurrentScope, *this);
  auto *const existing = ctx.Module->getNamedGlobal(symbol);
  const auto shares = value == nullptr or var_sym->Kind == VariableKind::FnMock;
  if (existing != nullptr and not shares) { Ice(*this, "two constants mangle to \"" + symbol + "\""); }
  const auto llvm_global_var = existing != nullptr ? existing : new llvm::GlobalVariable(
    *ctx.Module, coerced_val->getType(), true, llvm::GlobalValue::ExternalLinkage,
    llvm::cast<llvm::Constant>(coerced_val), symbol);

  if (coerced_val->getType() != llvm_type) {
    llvm_global_var->setAlignment(ctx.Module->getDataLayout().getABITypeAlign(llvm_type));
    var_sym->LlvmInfo->ValueType = llvm_type;
  }

  // Register in the llvm info.
  var_sym->LlvmInfo->Alloca = llvm_global_var;
}

auto spp::asts::CmpStatementAst::MarkFromUseStatement() -> void {
  // Setter for marking if its from a "use"-var statement.
  _FromUseStatement = true;
}

auto spp::asts::CmpStatementAst::IsFromUseStatement() const -> bool {
  // Getter for the marked "use"-var flag.
  return _FromUseStatement;
}

auto spp::asts::CmpStatementAst::_ScopeSlot() -> Scope** {
  return &_Scope;
}

SPP_MOD_END
