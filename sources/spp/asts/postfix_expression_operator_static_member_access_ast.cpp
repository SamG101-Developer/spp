module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.type_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_ast;
import spp.asts.type_postfix_expression_operator_nested_type_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_fn;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.ptr;
import spp.utils.strings;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::analyse::utils::member_lookup, ResolvedMember);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Whether an expression is a namespace path ("a::b"): an identifier reached
  /// only by "::" accesses.
  static auto IsNsPath(ExpressionAst const &path) -> bool;

  /// An abstract overload a method's "$" mock holds, if it holds one.
  static auto AbstractOverloadOf(TypeRef const &mock) -> FunctionPrototypeAst const*;
}

/// [CHECKED]
auto spp::asts::IsNsPath(ExpressionAst const &path) -> bool {
  auto const *expr = &path;
  while (const auto postfix = expr->To<PostfixExpressionAst>()) {
    if (postfix->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>() == nullptr) {
      return false;
    }
    expr = postfix->Lhs.get();
  }
  return expr->To<IdentifierAst>() != nullptr;
}

auto spp::asts::AbstractOverloadOf(TypeRef const &mock) -> FunctionPrototypeAst const* {
  auto const *const mock_sym = mock.KindSymbol();
  if (mock_sym == nullptr or mock_sym->LinkedScope == nullptr) { return nullptr; }
  for (auto const *ext_scope : mock_sym->LinkedScope->GetDirectSupScopes()) {
    auto const *const proto = analyse::utils::fn_values::FnBlockOf(*ext_scope).second;
    if (proto != nullptr and proto->AbstractAnnotation != nullptr) { return proto; }
  }
  return nullptr;
}

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::PostfixExpressionOperatorStaticMemberAccessAst(
  decltype(TokDblColon) &&tok_dbl_colon,
  decltype(Name) &&name) :
  TokDblColon(std::move(tok_dbl_colon)),
  Name(std::move(name)) {
}

spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::~PostfixExpressionOperatorStaticMemberAccessAst() = default;

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::PosStart() const -> std::size_t {
  // Use the "::" token.
  return Name->PosStart();
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::PosEnd() const -> std::size_t {
  // Use the name.
  return Name->PosEnd();
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto p = MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(
    AstClone(TokDblColon),
    AstClone(Name));
  p->_IsWrittenOnSelf = _IsWrittenOnSelf;
  return p;
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("::");
  SPP_STRING_APPEND(Name);
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The member is looked up here, in the scope the access is
  // analysed in, and reused from now on ("_Resolve").
  if (Lhs->To<TypeAst>() != nullptr) { _AnalyseTypeMember(sm, meta); }
  else { _AnalyseNsMember(sm, meta); }
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::_AnalyseTypeMember(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using member_lookup::MemberAccessForm;

  // The member exists on the type, or on the type it forwards to.
  const auto lhs_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(Lhs->As<TypeAst>()));
  if (lhs_sym != nullptr and lhs_sym->LinkedScope != nullptr) {
    sup_attachment::QueryHeadersFor(*lhs_sym->LinkedScope, *Name, sm, meta);
  }
  const auto [owner, member, _] = meta.Facts->Members.Set(*this, _LookUp(sm));
  if (member == nullptr) {
    member_lookup::RaiseMemberNotFound(
      *owner, TypeRef::Of(*Lhs->As<TypeAst>(), *sm.CurrentScope), *Name, MemberAccessForm::Static,
      *sm.CurrentScope);
  }

  // A method named as a value (its "$" mock), visible through any
  // block declaring it, as a "." access is.
  if (member->Kind == VariableKind::FnMock) {
    lsp::resolution_index::RecordVariable(*Name, sm, meta, FromPtr(member));
    ignore = member_lookup::CheckMethodVisible(*owner->LinkedScope, *Name, sm, meta);

    // An abstract method has no body. As a value named on a concrete
    // type ("let g = A::f", "(A::f)(&b)"), nothing resolves it again
    // per receiver, as a call through "Self" or a generic parameter
    // is. Called directly, the call checks the overload it picks.
    // Todo: any abstract overload rejects the value, even when an
    //  expected type picks one with a body ("let g: FunRef[(&A, S32),
    //  S32] = A::f"). Raise here only when every overload is abstract,
    //  and check the picked one where an expected type picks it.
    if (not IsCalleeOfCall() and not IsWrittenOnSelf() and not owner->IsGn()) {
      if (auto const *const proto = AbstractOverloadOf(InferTypeRef(sm, meta)); proto != nullptr) {
        Raise<SppFunctionCallAbstractFunctionError>(ERR_ARGS(*proto, *this));
      }
    }
    return;
  }

  // A class attribute belongs to a value of the type, so it is
  // reached with "." instead. Of what "::" reaches (a constant of
  // the name does not make an attribute ambiguous), the nearest
  // declaration is the one meant.
  RaiseIf<SppMemberAccessRuntimeOperatorExpectedError>(
    not member_lookup::MemberReachableBy(*member, MemberAccessForm::Static),
    ERR_ARGS(*Name, *TokDblColon, "attribute"));
  if (auto *const declared = member_lookup::CheckClosestMember(
    member_lookup::ClosestMembers(*owner->LinkedScope, *Name, MemberAccessForm::Static), *Name, sm, meta);
    declared != nullptr) {
    lsp::resolution_index::RecordVariable(*Name, sm, meta, FromPtr(declared));
  }
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::_AnalyseNsMember(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A namespace path, not a variable or any other value ("f()::x",
  // "a.b::x").
  RaiseIf<SppMemberAccessRuntimeOperatorExpectedError>(
    not IsNsPath(*Lhs) or sm.CurrentScope->FindVarSymbol(FromPtr(Lhs->To<IdentifierAst>())) != nullptr,
    ERR_ARGS(*Lhs, *TokDblColon, IsNsPath(*Lhs) ? "variable" : "expression"));

  // A constant or a namespace of the namespace's own: "ns::x"
  // reaches nothing its parents declare, so neither does a
  // suggestion.
  auto const *const ns_scope = sm.CurrentScope->FindNsScope(*Lhs);
  auto *const member = ns_scope->FindVarSymbol(FromPtr(Name.get()), true);
  if (member == nullptr and not ns_scope->HasNsSymbol(FromPtr(Name.get()), true)) {
    member_lookup::RaiseMissingIdentifierAndClosestOptions(
      *Name, ns_scope->GetAllVarSymbols(true), ns_scope->GetAllNsSymbols(true));
  }

  // A constant is visible from here, an import only in the module
  // importing it; a namespace has no visibility of its own.
  meta.Facts->Members.Set(*this, _LookUp(sm));
  if (member != nullptr) {
    visibility_utils::CheckModuleMemberVisibility(*member, *Name, *ns_scope, sm, meta);
    lsp::resolution_index::RecordVariable(*Name, sm, meta, FromPtr(member));
  }
  else {
    lsp::resolution_index::RecordNamespaceMember(*Name, sm, meta, *ns_scope);
  }
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  // In a constant context the caller wants a value,
  // not a load. Resolve recursively and return the
  // result from the meta context.
  if (ctx.InConstantContext) {
    QueryCompTime(sm, meta);
    if (const auto folded = std::move(meta.CompTimeResult); folded != nullptr) {
      return folded->CodeGen(sm, meta, ctx);
    }
  }

  // A constant with a global is loaded from it; a method (or a
  // namespaced function) named as a value is its "$" mock's
  // constant, the "{fn, env}" pair, and without one there is
  // nothing to load.
  const auto [owner, var_sym, _] = _Resolve(sm, meta);
  if (var_sym->LlvmInfo->Alloca != nullptr) {
    return codegen::LoadGlobalConstant(
      *var_sym->LlvmInfo, owner != nullptr ? "load.static_type_member" : "load.static_ns_member",
      ctx);
  }
  if (var_sym->Kind == VariableKind::FnMock) { return nullptr; }

  // Only a type's constant typed by a "sup" block's generic ("cmp
  // n: T") has no global (only the template is generated), so its
  // folded value is emitted in place.
  SPP_ASSERT(owner != nullptr);
  QueryCompTime(sm, meta);
  const auto folded = std::move(meta.CompTimeResult);
  SPP_ASSERT(folded != nullptr);

  // The value is the template's, written in terms of its block's
  // parameters ("Unit[T]()", "Self()"), which name nothing here. It
  // is read in the block that declares it for this instance, where
  // they are bound, with "Self" as the type named.
  if (owner->InstanceOf == nullptr) { return folded->CodeGen(sm, meta, ctx); }
  const auto declaring = member_lookup::ScopesDeclaringVar(*owner->LinkedScope, *Name);
  const auto in = genex::find_if(declaring, [var_sym](auto const &d) { return d.Symbol == var_sym; });
  auto bindings = GenericSubst();
  BindSelf(bindings, *owner->FqName(), *sm.CurrentScope);
  return folded->ReadExpr(ExprSubst::Across(
    in != declaring.end() ? *in->Where : *owner->LinkedScope, std::move(bindings), *sm.CurrentScope))
    ->CodeGen(sm, meta, ctx);
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Handle accessing a symbol on a type.
  const auto [owner, sym, _] = _Resolve(sm, meta);
  if (owner != nullptr) {
    // In a template's body, the type is the one the call being evaluated has it
    // as ("Self::k" is "C[4]::k").
    auto const *const lhs_type = Lhs->To<TypeAst>();
    const auto owner_id = lhs_type != nullptr and not meta.CompTimeGns.IsEmpty()
      ? SubstituteTypeId(sm.CurrentScope->TypeIdOf(*lhs_type), meta.CompTimeGns)
      : NameTypeIdOf(*owner);
    if (owner_id != nullptr and IsClosedTypeId(owner_id)) {
      if (const auto read = comp_generics::FindCompMemberId(owner_id, Name->NameId()); read != nullptr) {
        if (const auto value = sm.CurrentScope->CompAstOf(read);
          value != nullptr and value->To<LiteralAst>() != nullptr) {
          comp_generics::SettleValueType(*value, *sym, *owner->LinkedScope);
          meta.CompTimeResult = AstClone(value.get());
          return;
        }
      }
    }
    comp_generics::EvaluateConstant(*sym, *this, FromPtr(owner->LinkedScope), sm, meta);
    return;
  }

  // A constant in a namespace, read where it is declared.
  comp_generics::EvaluateConstant(*sym, *this, sym->ScopeDefinedIn ? *sym->ScopeDefinedIn : *sm.CurrentScope, sm, meta);
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  //
  IMPORT_UTILS;
  const auto [owner, sym, where] = _Resolve(sm, meta);
  sym->QueryType();

  // A method's "$" mock is declared in its "sup" block, so it is
  // named as a nested type of the owner: "main::A::$Method". There
  // is one mock per "sup" block the overloads are written in, each
  // given all of them ("ScopeManager::CoalesceMethodMock").
  if (owner != nullptr) {
    if (sym->Kind == VariableKind::FnMock and sym->Type->IsTypeIdentifier()) {
      return MakeShared<TypePostfixExpressionAst>(
        AstCloneShared(owner->FqName()), MakeShared<TypePostfixExpressionOperatorNestedTypeAst>(
          nullptr, shared_cast<TypeIdentifierAst>(AstCloneShared(sym->Type))));
    }
    return sym->Type;
  }

  // A namespace's member's type, as its namespace names it. The class symbol
  // names the type without its convention, so a borrowed constant's ("cmp k:
  // &StrView") is put back, as a bare read of it keeps it.
  const auto named = where->FindTypeSymbol(FromPtr(sym->Type.get()))->FqName();
  auto const *const conv = sym->Type->GetConvention();
  return conv != nullptr ? named->WithConvention(AstClone(conv)) : named;
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // A member is read where its owner (or the type it forwards to) declares it, which binds the parameters its type
  // names; a method's "$" mock is named as a nested type of the owner ("InferType"). A namespace member is read in
  // its namespace.
  IMPORT_UTILS;
  const auto [owner, sym, where] = _Resolve(sm, meta);
  if (owner != nullptr and sym->Kind == VariableKind::FnMock and sym->Type->IsTypeIdentifier()) {
    return TypeRef::Of(*InferType(sm, meta), *sm.CurrentScope);
  }
  return sym->TypeRefIn(*where);
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::_Resolve(
  ScopeManager const &sm, CompilerMetaData const &meta) -> ResolvedMember {
  const auto found = meta.Facts->Members.Find(*this);
  return found.has_value() ? *found : _LookUp(sm);
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::_LookUp(
  ScopeManager const &sm) const -> ResolvedMember {
  //
  IMPORT_UTILS;
  using member_lookup::MemberAccessForm;

  // A namespace's own constant.
  auto const *const lhs_as_type = Lhs->To<TypeAst>();
  if (lhs_as_type == nullptr) {
    return member_lookup::MemberOfNs(*sm.CurrentScope->FindNsScope(*Lhs), *Name);
  }

  // A type's member as "::" reaches it, else the forwarded-to type's.
  auto &owner = *sm.CurrentScope->FindTypeSymbol(FromPtr(lhs_as_type));
  const auto own = member_lookup::MemberOfType(owner, *Name, MemberAccessForm::Static);
  if (own.Member == nullptr) {
    const auto lhs_ref = TypeRef::Of(*lhs_as_type, *sm.CurrentScope);
    auto *const fwd = marker_sups::FwdTargetOf(marker_sups::FindFwdSups(lhs_ref, *sm.CurrentScope).first).Symbol;
    if (fwd != nullptr and fwd->LinkedScope != nullptr) {
      const auto via_fwd = member_lookup::MemberOfType(*fwd, *Name, MemberAccessForm::Static);
      if (via_fwd.Member != nullptr) { return via_fwd; }
    }
  }
  return own;
}

auto spp::asts::PostfixExpressionOperatorStaticMemberAccessAst::ExprParts() const -> Vec<IdentifierAst*> {
  // Static member access does not have any expression parts.
  return {Name.get()};
}

SPP_MOD_END
