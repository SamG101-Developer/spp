module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.identifier_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.borrows;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.cmp_statement_ast;
import spp.asts.generic_argument_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_type;
import spp.lsp.resolution_index;
import spp.utils.ice;
import spp.utils.interner;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::IdentifierAst::FromType(
  TypeAst const &val) -> Unique<IdentifierAst> {
  return MakeUnique<IdentifierAst>(val.PosStart(), Str(val.LastTypePart()->Name));
}

spp::asts::IdentifierAst::IdentifierAst(
  const std::size_t pos,
  decltype(Val) val) :
  Val(std::move(val)),
  _Pos(pos),
  _NameId(spp::utils::Intern(Val)) {
}

spp::asts::IdentifierAst::IdentifierAst(
  const std::size_t pos,
  decltype(Val) val,
  const spp::utils::InternedId name_id) :
  Val(std::move(val)),
  _Pos(pos),
  _NameId(name_id) {
}

auto spp::asts::IdentifierAst::OfNameId(
  const spp::utils::InternedId name_id) -> Unique<IdentifierAst> {
  return Unique<IdentifierAst>(new IdentifierAst(0uz, Str(spp::utils::InternedText(name_id)), name_id));
}

auto spp::asts::IdentifierAst::TakeSpanOf(Ast const &written) -> void {
  _Pos = written.PosStart();
  _ForTok = written.PosEnd() > _Pos ? written.PosEnd() - _Pos : 0;
}

auto spp::asts::IdentifierAst::MappedFromTok(
  TokenAst const &tok, decltype(Val) val) -> Unique<IdentifierAst> {
  //
  // As many raw tokens as the token covers, which is not always
  // its length: a keyword ("self", "and") is one raw token.
  auto id = MakeUnique<IdentifierAst>(tok.PosStart(), std::move(val));
  id->_ForTok = tok.PosEnd() - tok.PosStart();
  return id;
}

spp::asts::IdentifierAst::~IdentifierAst() = default;

auto spp::asts::IdentifierAst::operator==(
  IdentifierAst const &that) const -> bool {
  return EqualsIdentifier(that) == Ordering::equal;
}

auto spp::asts::IdentifierAst::EqualsIdentifier(
  IdentifierAst const &other) const -> Ordering {
  // Compare the interned identifiers.
  return _NameId == other._NameId
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::IdentifierAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Into reverse hook.
  return other.EqualsIdentifier(*this);
}

auto spp::asts::IdentifierAst::PosStart() const -> std::size_t {
  // Raw position field.
  return _Pos;
}

auto spp::asts::IdentifierAst::PosEnd() const -> std::size_t {
  // Raw position field incremented by the token data length.
  return _ForTok ? _Pos + _ForTok : _Pos + Val.length();
}

auto spp::asts::IdentifierAst::Clone() const -> Unique<Ast> {
  // The copy spells the same name, so it carries the
  // id over rather than interning the string again. A
  // name mapped from a token keeps that token's length.
  auto id = Unique<IdentifierAst>(new IdentifierAst(_Pos, Str(Val), _NameId));
  id->_ForTok = _ForTok;
  id->_StampedCompId = _StampedCompId;
  return id;
}

auto spp::asts::IdentifierAst::ToString() const -> Str {
  // Just use the internal value.
  return Val;
}

auto spp::asts::IdentifierAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Check there is a symbol with the same name in the
  // current scope. Also check for invalid "self" (just
  // a custom error for "self" in a non-method context).
  const auto sym = sm.CurrentScope->FindVarSymbol(*this);

  // A comp parameter (or a binding of one) named here is recorded, as a type parameter's name is: wherever the name
  // is read from then, it means this parameter ("Scope::FindBoundVarSymbolById"), not whatever its spelling finds
  // there.
  if (sym != nullptr) { type_resolution::StampComp(*this, *sym); }

  // A namespace is only named as the left-hand side of a static member access
  // ("std::x"); anywhere else it is no value. Todo: Possibly change "allow ns"
  // to "what are we looking for?" (var or ns -> compare).
  if (sym == nullptr and not (meta.AllowNamespaceName and sm.CurrentScope->HasNsSymbol(*this))) {
    RaiseIf<SppSelfIdentifierInvalidContextError>(Val == "self", ERR_ARGS(*this));
    member_lookup::RaiseMissingIdentifierAndClosestOptions(*this, sm.CurrentScope->GetAllVarSymbols(), {});
  }

  // One found as an import names nothing: its "use" is what raises that.
  if (sym != nullptr and sym->IsImport()) { sym->QueryType(); }

  // A pack, a function's or a comp one, is no value: it is named whole only
  // where it is spread, folded or forwarded ("AllowPackWhole"), and "(..xs)"
  // is its tuple.
  if (sym != nullptr and sym->IsVariadic) { sym->QueryType(); }
  RaiseIf<SppPackNotValueError>(
    sym != nullptr and sym->Pack.has_value() and
    not meta.AllowPackWhole,
    ERR_ARGS(*this, *sym->Name));

  // A parameter's default is analysed where the parameters are
  // in scope, but it is copied into the calls, where this name
  // would mean whatever the caller has under it.
  RaiseIf<SppDefaultValueNamesParameterError>(
    meta.DefaultValueScope != nullptr and sym != nullptr and sym->Kind == VariableKind::Local
    and meta.DefaultValueScope->HasVarSymbol(*this, true),
    ERR_ARGS(*this));

  // Enforce module-level visibility on the accessed symbol.
  if (sym != nullptr and sym->ScopeDefinedIn != nullptr and sym->ScopeDefinedIn->LinkedTypeSymbol == nullptr) {
    visibility_utils::CheckModuleMemberVisibility(*sym, *this, *sym->ScopeDefinedIn, sm, meta);
  }

  // Use the hook to record information for the resolution and
  // completion plugin.
  lsp::resolution_index::RecordIdentifier(*this, sm, meta, FromPtr(sym));
}

auto spp::asts::IdentifierAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &) -> void {
  IMPORT_UTILS;
  // A name evaluated as a value uses what it names: a holder
  // used again after a conflict with one of its loans means the
  // loan was live then.
  if (const auto sym = sm.CurrentScope->FindVarSymbol(*this); sym != nullptr) {
    borrows::RaiseIfConflictedUse(*sym, *sm.CurrentScope);
  }
}

auto spp::asts::IdentifierAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  // Get the allocation for the variable from the current
  // scope. The "alloca" will have been filled from wherever
  // this identifier was introduced ("let", param, etc).
  const auto var_sym = sm.CurrentScope->FindVarSymbol(*this);

  // An identifier that reaches code generation with no symbol
  // behind it is an internal error. Report it as one, naming
  // the identifier, rather than reading through the null pointer
  // - the same way the missing-allocation check below does. Todo:
  // This *can* trigger when a symbol is used on the left and right
  // like "let x = x.something()" when rebinding symbol names.
  if (var_sym == nullptr) { Ice(*this, *sm.CurrentScope, "Target identifier has no symbol"); }

  // A "Void" value is the one constant "{}", so nothing is read:
  // a by-value "Void" parameter is stripped and has no slot to
  // read from.
  if (var_sym->Type != nullptr
    and type_predicates::IsTypeVoid(var_sym->TypeRefIn(*sm.CurrentScope), *sm.CurrentScope)) {
    return codegen::VoidStructValue(ctx);
  }

  // A comp generic's global is made with its function, but a
  // default naming one is run by the caller, which may be
  // generated first: its value is used as it is.
  if (var_sym->LlvmInfo->Alloca == nullptr and var_sym->IsBound()) {
    QueryCompTime(sm, meta);
    const auto value = std::move(meta.CompTimeResult);
    return codegen::CoerceToSlot(
      value->CodeGen(sm, meta, ctx), var_sym->TypeRefIn(*sm.CurrentScope),
      value->To<ExpressionAst>()->InferTypeRef(sm, meta), sm, "comp.generic", ctx);
  }

  // A symbol with no address by this point is an internal
  // error. Report it as one rather than asserting, so the
  // failure names the identifier.
  if (var_sym->LlvmInfo->Alloca == nullptr) { Ice(*this, *sm.CurrentScope, "Target identifier has no allocation"); }

  // Handle local variable allocation extraction + load.
  // This is from normal "let" statements via their local
  // variable asts.
  if (llvm::isa<llvm::AllocaInst>(var_sym->LlvmInfo->Alloca)) {
    // A binding that can be moved is read by value only to be moved: from here
    // on, a debugger shows it as not available.
    const auto alloca = llvm::cast<llvm::AllocaInst>(var_sym->LlvmInfo->Alloca);
    const auto value = ctx.Builder.CreateLoad(alloca->getAllocatedType(), alloca, "load.local");
    codegen::EndVariable(ctx, *var_sym->LlvmInfo);
    return value;
  }

  // Handle global constants. These values aren't created
  // with the normal stack alloca instruction, rather with
  // llvm's "ConstantXXX" method, wrapped into a global.
  if (llvm::isa<llvm::GlobalVariable>(var_sym->LlvmInfo->Alloca)) {
    return codegen::LoadGlobalConstant(*var_sym->LlvmInfo, "load.global", ctx);
  }

  // Handle any other address the symbol was pointed at, such
  // as the payload a variant's flow-typed symbol is narrowed
  // onto by a case pattern. These carry no llvm type of its
  // own under opaque pointers, so the load goes through the
  // symbol's own type instead of through the instruction that
  // produced the address.
  const auto llvm_type = codegen::GetLlvmTypeOf(var_sym->TypeRefIn(*sm.CurrentScope), ctx);
  SPP_ASSERT(llvm_type != nullptr);
  return ctx.Builder.CreateLoad(llvm_type, var_sym->LlvmInfo->Alloca, "load.flow");
}

auto spp::asts::IdentifierAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Extract the value from the symbol table and return it. The name was resolved when it was analysed, which comes
  // first (an unknown one raises E26 there), so the symbol is found.
  const auto var_sym = sm.CurrentScope->FindVarSymbol(*this);
  SPP_ASSERT(var_sym != nullptr);

  // A template's comp parameter is what the call being evaluated binds it to
  // ("n" for "get[5]()", or for a method of "Fr[5]"). Bound to nothing, it
  // stands for itself, as it does in a template's signature.
  if (var_sym->Kind == VariableKind::GnCompParam
    and var_sym->CompTimeValue == nullptr) {
    const auto bound = meta.CompTimeGns.CompOf(var_sym->ParamId());
    auto value = bound != nullptr ? sm.CurrentScope->CompAstOf(bound) : nullptr;
    if (value != nullptr) { comp_generics::SettleValueType(*value, *var_sym, *sm.CurrentScope); }
    else { value = AstClone(this); }
    meta.CompTimeResult = std::move(value);
    return;
  }

  // Anything else resolves through its value, read where it is declared.
  comp_generics::EvaluateConstant(
    *var_sym, *this, var_sym->ScopeDefinedIn ? *var_sym->ScopeDefinedIn : *sm.CurrentScope, sm, meta);
}

auto spp::asts::IdentifierAst::InferType(
  ScopeManager &sm, CompilerMetaData &) -> Shared<TypeAst> {
  // Extract the symbol from the current scope, as a variable
  // symbol.
  const auto var_sym = sm.CurrentScope->FindVarSymbol(*this);
  if (var_sym == nullptr) { return nullptr; }
  var_sym->QueryType();
  return var_sym->Type;
}

auto spp::asts::IdentifierAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &) -> TypeRef {
  // The variable's type, resolved here as its "InferType"
  // would be read.
  const auto var_sym = sm.CurrentScope->FindVarSymbol(*this);
  return var_sym ? var_sym->TypeRefIn(*sm.CurrentScope) : TypeRef{};
}

auto spp::asts::IdentifierAst::ToFnIdentifier() const -> Unique<IdentifierAst> {
  // The name as written behind the compiler-only "$" prefix
  // (the lexer has no "$" token, so it cannot be written):
  // "func_name" becomes "$func_name". Kept verbatim, so each
  // function name has its own mock.
  return MakeUnique<IdentifierAst>(_Pos, "$" + Val);
}

auto spp::asts::IdentifierAst::AnkerlHash() const -> std::size_t {
  // Consistent with "EqualsIdentifier", which decides
  // equality on the id, and a multiply rather than a
  // pass over the string.
  return Hash<spp::utils::InternedId>()(_NameId);
}

auto spp::asts::IdentifierAst::ExprParts() const -> Vec<IdentifierAst*> {
  return {const_cast<IdentifierAst*>(this)};
}

auto spp::asts::IdentifierAst::ReadExpr(
  analyse::scopes::ExprSubst const &sub) const -> Shared<ExpressionAst> {
  IMPORT_UTILS;
  // A comp parameter (or a binding of one) is read by its identity where it was written, with the bindings applied
  // ("type_resolution::ReadComp"). Any other name - a local, a constant, a function - is opaque, and kept.
  return type_resolution::ReadComp(*this, sub);
}

SPP_MOD_END
