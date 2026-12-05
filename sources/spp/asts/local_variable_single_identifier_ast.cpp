module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.local_variable_single_identifier_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.borrows;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.asts.convention_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_type;
import spp.utils.ice;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LocalVariableSingleIdentifierAst::LocalVariableSingleIdentifierAst(
  decltype(TokMut) &&tok_mut,
  decltype(Name) name,
  decltype(Alias) &&alias) :
  TokMut(std::move(tok_mut)),
  Name(std::move(name)),
  Alias(std::move(alias)) {
}

spp::asts::LocalVariableSingleIdentifierAst::~LocalVariableSingleIdentifierAst() = default;

auto spp::asts::LocalVariableSingleIdentifierAst::PosStart() const -> std::size_t {
  // Use the "mut" token or name.
  return TokMut ? TokMut->PosStart() : Name->PosStart();
}

auto spp::asts::LocalVariableSingleIdentifierAst::PosEnd() const -> std::size_t {
  // Use the alias or name.
  return Alias ? Alias->PosEnd() : Name->PosEnd();
}

auto spp::asts::LocalVariableSingleIdentifierAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto l = MakeUnique<LocalVariableSingleIdentifierAst>(
    AstClone(TokMut),
    AstCloneShared(Name),
    AstClone(Alias));
  l->Conv = AstClone(Conv);
  l->_FromCasePattern = _FromCasePattern;
  l->DeclareIn = DeclareIn;
  return l;
}

auto spp::asts::LocalVariableSingleIdentifierAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokMut).append(TokMut ? " " : "");
  SPP_STRING_APPEND(Name).append(Alias ? " " : "");
  SPP_STRING_APPEND(Alias);
  SPP_STRING_END;
}

auto spp::asts::LocalVariableSingleIdentifierAst::BindsByMove() const -> bool {
  // A name binds what it stands for, unless it asks for it through a borrow, which leaves the value where it was.
  return Conv == nullptr;
}

auto spp::asts::LocalVariableSingleIdentifierAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Get the value and its type from the "meta" information.
  const auto val = meta->LetStatementFromUninitialized
    ? nullptr
    : meta->LetStatementValue;

  const auto val_type = meta->LetStatementValue != nullptr
    ? meta->LetStatementValue->InferType(sm, meta)
    : nullptr;

  // Create a variable symbol for this identifier and value. A type inferred from the value, one analysis made (a
  // call's return type), is placed at the binding: an error naming it ("type declared here") points at this "let", not
  // into generated code.
  const auto sym_name = Alias != nullptr ? Alias->Name : Name;
  auto sym = MakeShared<VariableSymbol>(
    sym_name,
    meta->LetStatementExplicitType != nullptr
      ? meta->LetStatementExplicitType
      : TypeAst::WithSourceSpanAtIfNone(Shared<TypeAst>(val_type), *sym_name),
    _Home(sm),
    sym_name->Val.starts_with("$") ? VariableKind::Temporary : VariableKind::Local,
    TokMut != nullptr or (Conv and *Conv == ConventionTag::MUT));

  // Update the type if there is a convention present.
  if (Conv != nullptr) {
    sym->Type = sym->Type->WithConvention(AstClone(Conv));
  }

  // Set the initialization AST (for errors).
  memory_state::StateOf(*sm->CurrentScope, *sym).AstInitialization = Name.get();
  memory_state::StateOf(*sm->CurrentScope, *sym).AstLastInitialization = Name.get();

  if (val != nullptr) {
    // Set borrow asts based on the value's type's convention.
    if (const auto conv = val_type->GetConvention(); conv != nullptr) {
      sym->MemInfo->AstBorrowed = val;
    }

    // A pattern's binding records the place it is read off, which an
    // "is" makes it a view of ("VariableSymbol::ViewRoot").
    if (const auto place = _FromCasePattern ? regions::PlaceOf(*val, *sm->CurrentScope) : Nullopt; place.has_value()
      and genex::none_of(place->Steps, [](auto const &step) { return step.Opaque; })) {
      sym->ViewRoot = place->Root;
      sym->ViewSteps = place->Steps
        | genex::views::transform([](auto const &step) { return step.Name; }) | genex::to<Vec>();
    }
  }

  else {
    // Mark an uninitialized variable as "moved"
    memory_state::StateOf(*sm->CurrentScope, *sym).AstMoved = this;
  }

  // Add the symbol to the current scope, and record it as
  // this scope's "let" binding: every later walk declares
  // it again here, rather than finding whichever binding
  // of the name the scope declared last (shadowing issues).
  _Symbol = sym;
  _Home(sm)->RecordLetBinding(sym);
  _Home(sm)->DeclareLetBinding(sym);
}

auto spp::asts::LocalVariableSingleIdentifierAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // No value => nothing to check, only the binding to declare.
  IMPORT_UTILS;
  if (meta->LetStatementFromUninitialized) {
    ignore = _Declare(sm);
    return;
  }

  // The value is checked before this binding is declared, so the name means whatever it did before ("let x = f(x)"),
  // and anything the value does on the way - an early "ret" out of a "?" - happens with this binding not yet holding
  // anything. What the value hands a borrow to (a coroutine handle, a closure) finds this binding through
  // "AssignmentTargetSymbol". A binding written with a borrow convention borrows its value rather than taking it:
  // "is Some[T](&val)" looks at the payload, it does not move it off the subject.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta->AssignmentTargetSymbol = _Symbol.get();
    meta->LetStatementValue->Stage8_CheckMemory(sm, meta);
  }

  // An "is" binding is a view of the part it is read off (its owner keeps it, "regions::IsView"): binding it takes
  // nothing, so the part only has to be there to read.
  auto const *const binding = _Binding(sm);
  const auto takes = Conv == nullptr and (binding == nullptr or not regions::IsView(*binding));
  mem_utils::ValidateSymbolMemory(
    *meta->LetStatementValue, *this, *sm, meta,
    {.CheckMove = takes, .CheckMoveFromBorrowedCtx = takes, .MarkMoves = takes,
      .Dest = mem_utils::MoveDest::kStaysInFrame});

  // A holder moved in whole ("let d = c", "let t = (c, 1)", "let w = W(f=c)") hands its loans to this binding. A part
  // taken off a holder ("let (g, ..) = pair", which binds "pair.0") may carry any of the loans the whole holds, so it
  // shares them; the rest stays with the whole. Both found before this binding is declared, which may shadow them.
  const auto moved_in = takes ? mem_utils::HoldersMovedIn(*meta->LetStatementValue, *sm->CurrentScope) : Vec<VariableSymbol*>();
  auto const *const part_of = takes and regions::IsAttr(meta->LetStatementValue, sm)
    ? regions::PlaceOf(*meta->LetStatementValue, *sm->CurrentScope)->Root
    : nullptr;

  // Declare the binding, holding its value; what the value lent to it is held by it from here.
  const auto sym = _Declare(sm);
  memory_state::StateOf(*sm->CurrentScope, *sym).InitializedBy(*Name);
  auto &loans = memory_state::LoansOf(*sm->CurrentScope);
  memory_state::ActivateLoans(loans, *sym);
  for (auto const *from : moved_in) { memory_state::TransferLoans(loans, *from, *sym); }
  if (part_of != nullptr) { memory_state::ShareLoans(loans, *part_of, *sym); }

  // What the value borrows has to outlive this binding: a block value can borrow what it declares itself.
  borrows::EnforceBorrowsOutliveHolder(*sym, nullptr, *this, *sm);

  // A binding that borrows its value ("is A(&mut n, ..)") holds a loan of the place it names, to its last use. Read
  // off a holder of loans (a "case" subject's temporary holding "v[0]"), it borrows into what that holder borrows, so
  // it holds those loans too, as a part taken off a holder does.
  if (Conv != nullptr) {
    sym->MemInfo->AstBorrowed = Conv.get();
    auto borrowed = regions::PlaceAtOf(*meta->LetStatementValue, *sm->CurrentScope);
    auto *const root = borrowed.Of.has_value() ? borrowed.Of->Root : nullptr;
    loans.emplace_back(memory_state::Loan{.Borrowed = std::move(borrowed), .IsMut = *Conv == ConventionTag::MUT, .Holder = sym});
    if (root != nullptr) { memory_state::ShareLoans(loans, *root, *sym); }
  }
}

auto spp::asts::LocalVariableSingleIdentifierAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;
  // Create the alloca for the variable.
  const auto uid = "." + Uid();
  const auto borrows = Conv != nullptr;
  const auto llvm_type = borrows
    ? static_cast<llvm::Type*>(llvm::PointerType::get(*ctx->Context, 0))
    : meta->LetStatementPrecomputedValue != nullptr
    ? meta->LetStatementPrecomputedValue->getType()
    : codegen::GetLlvmTypeOf(TypeRef::Of(*meta->LetStatementExplicitType, *sm->CurrentScope), ctx);
  SPP_ASSERT(llvm_type != nullptr);

  // The storage for this variable. Normally a fresh alloca at the top of the function, but inside a coroutine the
  // resume prologue has already pointed the symbol at its env field (its frame lives on the caller's stack). Reuse
  // that pre-set alloca storage instead of allocating a fresh non-persisting slot.
  const auto var_sym = _Binding(sm);

  // Void could have been introduced via a generic implementation,
  // so just prevent allocas from Void types.
  const auto is_void = codegen::IsValuelessType(llvm_type);
  auto alloca = var_sym->LlvmInfo->Alloca;
  if (alloca == nullptr and not is_void) {
    alloca = codegen::LlvmEntryAlloca(llvm_type, "local.alloca" + Name->Val + "." + uid, ctx);
    var_sym->LlvmInfo->Alloca = alloca;

    // Described for a debugger, as a parameter where the value is an argument.
    // A binding a coroutine keeps in its frame is not one this makes, and so is
    // not described.
    auto type_ref = var_sym->TypeRefIn(*sm->CurrentScope);
    if (borrows and not type_ref.IsBorrowed()) {
      type_ref = type_ref.WithConvention(*Conv == ConventionTag::MUT ? ConventionTag::MUT : ConventionTag::REF);
    }
    const auto argument = llvm::dyn_cast_or_null<llvm::Argument>(meta->LetStatementPrecomputedValue);
    codegen::DeclareVariable(
      *ctx, *var_sym->LlvmInfo, (Alias != nullptr ? Alias->Name : Name)->Val, type_ref, Name->PosStart(),
      argument != nullptr ? argument->getArgNo() + 1 : 0);
  }

  // Generate the initializer expression. A function/closure
  // parameter has no initializer expression to codegen - its
  // value is an already-generated llvm::Argument, so that takes
  // priority over evaluating "LetStatementValue".
  if (meta->LetStatementPrecomputedValue != nullptr and not is_void) {
    ctx->Builder.CreateStore(meta->LetStatementPrecomputedValue, alloca);
  }
  else if (not meta->LetStatementFromUninitialized) {
    const auto _meta_guard = MetaGuard(meta);
    meta->AssignmentTarget = Alias != nullptr ? Alias->Name : Name;
    meta->LlvmAssignmentTarget = alloca;

    // What a borrow binds is the address of the value, not
    // the value: the same lowering a borrow argument gets.
    auto llvm_val = borrows
      ? codegen::LlvmAddrOf(*meta->LetStatementValue, sm, meta, ctx)
      : meta->LetStatementValue->Stage11_CodeGen(sm, meta, ctx);

    // Read before this binding is declared: "let val = val.val"
    // would otherwise ask the new "val" for a "val" attribute.
    const auto value_ref = meta->LetStatementValue->InferTypeRef(sm, meta);

    // The declared type may be a variant that the initializer
    // is only a member of ("let x: Opt[S32] = Some(val=1)"),
    // in which case the value has to be tagged and copied into
    // the payload. Storing it raw put the member at offset zero,
    // on top of the tag, so the slot read back as whatever the
    // member's first bytes happened to be.
    // A "!" value ("let y = loop true { .. }") never arrives, so
    // there is nothing to coerce or store.
    const auto diverged = llvm_val == nullptr;
    if (not is_void and not borrows and not diverged and meta->LetStatementExplicitType != nullptr) {
      llvm_val = codegen::CoerceToSlot(
        llvm_val, TypeRef::Of(*meta->LetStatementExplicitType, *sm->CurrentScope), value_ref, *sm,
        "local.variant" + uid, ctx);
    }

    // Skip storing Void (created via generic implementation
    // analysis).
    if (not is_void and not diverged) { ctx->Builder.CreateStore(llvm_val, alloca); }
  }

  // A binding that can be moved is shown from here, once it holds its value
  // ("let x: T" only once it is given one).
  if (not meta->LetStatementFromUninitialized
    or meta->LetStatementPrecomputedValue != nullptr) {
    codegen::ResumeVariable(*ctx, *var_sym->LlvmInfo);
  }

  // Declare the binding, now its value is in place.
  ignore = _Declare(sm);

  // Alloca already added; return nullptr.
  return nullptr;
}

auto spp::asts::LocalVariableSingleIdentifierAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // The owning "let" resolved the value before this binding is declared ("LetStatementInitializedAst"), so its result
  // is taken, as a destructure's temporary takes it: resolving it again walked the value's scopes a second time, and a
  // value with a scope of its own ("let a = { n + 1 }" in a "cmp fun") crashed.
  const auto _meta_guard = MetaGuard(meta);
  meta->AssignmentTarget = Alias != nullptr ? Alias->Name : Name;
  if (const auto sym = _Declare(sm); sym != nullptr) {
    // Can be nullptr for the materialization into $ symbols.
    sym->CompTimeValue = std::move(meta->CompTimeResult);
  }
}

auto spp::asts::LocalVariableSingleIdentifierAst::_Home(
  ScopeManager const *sm) const -> Scope* {
  return DeclareIn != nullptr ? DeclareIn : sm->CurrentScope;
}

auto spp::asts::LocalVariableSingleIdentifierAst::_Own(
  ScopeManager const *sm) const -> VariableSymbol* {
  // A binding only ever analysed as a clone of another has no symbol of its own; the one its name finds is it.
  if (_Symbol != nullptr) { return _Symbol.get(); }
  return _Home(sm)->FindVarSymbol(Alias != nullptr ? Alias->Name.get() : Name.get());
}

auto spp::asts::LocalVariableSingleIdentifierAst::_Binding(
  ScopeManager const *sm) const -> VariableSymbol* {
  // A clone walked over its original's scope has no symbol of its own, and its binding is hidden until declared: it is
  // the one its original recorded there, the first of its name not already visible (the next, for a "let" shadowing
  // another of its name in the same scope).
  if (_Symbol != nullptr) { return _Symbol.get(); }
  auto const &scope = *_Home(sm);
  auto const *const name = Alias != nullptr ? Alias->Name.get() : Name.get();
  auto const *const visible = scope.FindVarSymbol(name, true);
  auto past_visible = visible == nullptr;
  for (auto const &recorded : scope.LetBindings) {
    if (recorded->Name->NameId() != name->NameId()) { continue; }
    if (past_visible) { return recorded.get(); }
    past_visible = recorded.get() == visible;
  }
  return _Own(sm);
}

auto spp::asts::LocalVariableSingleIdentifierAst::_Declare(
  ScopeManager *sm) const -> VariableSymbol* {
  // Put this binding back under its name, from here on in the scope.
  auto *const sym = _Binding(sm);
  if (sym != nullptr) {
    _Home(sm)->DeclareLetBinding(sym->SharedFromThis<VariableSymbol>());
  }
  return sym;
}

auto spp::asts::LocalVariableSingleIdentifierAst::Narrow(
  Shared<VariableSymbol> const &flow, Scope &scope) -> void {
  // The scope's record follows, so entering it hides the narrowed symbol, as it did the original.
  for (auto &recorded : scope.LetBindings) { if (recorded == _Symbol) { recorded = flow; } }
  for (auto &reached : scope.Reached) { if (reached == _Symbol.get()) { reached = flow.get(); } }
  _Symbol = flow;
  scope.DeclareLetBinding(flow);
}

auto spp::asts::LocalVariableSingleIdentifierAst::ExtractNames() const
  -> Vec<Shared<IdentifierAst>> {
  // Return the single name as a vector that can get appended to
  // from nesting.
  return {Name};
}

auto spp::asts::LocalVariableSingleIdentifierAst::ExtractName() const
  -> Shared<IdentifierAst> {
  // Return the single name (identifier) for matching capability.
  return Name;
}

SPP_MOD_END
