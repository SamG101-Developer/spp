module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.type_resolution;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.expr_parts;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.statement_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_ast;
import spp.asts.type_statement_ast;
import spp.asts.type_unary_expression_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericArgumentAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypePostfixExpressionAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::type_resolution {
  /// "ReadType", null where the type does not resolve.
  static auto ReadTypeOrNull(
    TypeAst const &written, ExprSubst const &sub) -> Shared<TypeAst>;

  /// A type parameter's default, written where "param" is, read in
  /// "read_in" with "bindings" applied. Null when there is no
  /// default, or it does not resolve.
  static auto ReadTypeDefault(
    GenericParameterAst const &param, GenericSubst bindings,
    Scope const &written_in, Scope const &read_in) -> Shared<TypeAst>;

  /// "ParamsBoundByArgs" over parameters held either way: owned
  /// by their group, or a filtered list of pointers.
  template <typename Param>
  static auto ParamsBoundByArgsIn(
    Span<Unique<GenericArgumentAst> const> args, Span<Param const> params) -> Vec<GenericParameterAst*>;

  /// A comp value read by its identity alone; null when it has an opaque part, or none.
  static auto ReadCompId(
    ExpressionAst const &written, ExprSubst const &sub)
    -> spp::Shared<ExpressionAst>;
}

auto spp::analyse::utils::type_resolution::ReadTypeOrNull(
  TypeAst const &written, ExprSubst const &sub) -> Shared<TypeAst> {
  const auto id = SubstituteTypeId(sub.Written->TypeIdOf(written), sub.Bindings);
  auto out = id != nullptr ? sub.Reading->TypeAstOf(id) : nullptr;
  return out != nullptr ? TypeAst::WithSourceSpanOf(std::move(out), written) : nullptr;
}

auto spp::analyse::utils::type_resolution::ReadTypeDefault(
  GenericParameterAst const &param, GenericSubst bindings,
  Scope const &written_in, Scope const &read_in) -> Shared<TypeAst> {
  if (param.TypeDefault == nullptr) { Ice(param, "optional type parameter has no default"); }
  return ReadTypeOrNull(*param.TypeDefault, ExprSubst::Across(written_in, std::move(bindings), read_in));
}

auto spp::analyse::utils::type_resolution::ReadCompId(
  ExpressionAst const &written, ExprSubst const &sub)
  -> spp::Shared<ExpressionAst> {
  namespace scopes = spp::analyse::scopes;
  const auto id = sub.Written->CompIdOf(written);
  const auto opaque = [](CompKey const &part) { return part.Kind == CompKey::Part::Opaque; };
  if (id == nullptr or id->Any(opaque)) { return nullptr; }
  const auto rewritten = SubstituteCompId(id, sub.Bindings);
  return rewritten != nullptr ? sub.Reading->CompAstOf(rewritten) : nullptr;
}

template <typename Param>
auto spp::analyse::utils::type_resolution::ParamsBoundByArgsIn(
  const Span<Unique<GenericArgumentAst> const> args, const Span<Param const> params) -> Vec<GenericParameterAst*> {
  // Whether a keyword argument (of either kind) names the
  // parameter, which no positional argument then binds.
  const auto taken_by_keyword = [&args](GenericParameterAst const *param) {
    return genex::any_of(args, [param](auto const &arg) {
      return arg->KeywordName() != nullptr and *arg->KeywordName() == *param->Name;
    });
  };

  // One cursor per kind ([0] type, [1] comp): a positional
  // argument binds the next parameter of its own kind.
  auto next = Arr<std::size_t, 2>{0, 0};
  auto out = Vec<GenericParameterAst*>();
  out.reserve(args.size());
  for (auto const &arg : args) {
    if (arg->KeywordName() != nullptr) {
      const auto it = genex::find_if(params, [&arg](auto const &param) { return *param->Name == *arg->KeywordName(); });
      out.emplace_back(it != params.end() ? std::to_address(*it) : nullptr);
      continue;
    }

    // A reference into "next", so advancing it moves that kind's
    // cursor. The cursor is one of the two slots in "next", for
    // type vs comp. A method's parameter inherited from its "sup"
    // block is bound by the receiver, never by a positional
    // argument: "f[3_u32, 1_u32]" on "sup [cmp ..xs: U32] T2[xs]"
    // binds the method's own "ys", not the block's "xs".
    const auto comp = arg->IsCompArg();
    auto &cursor = next[comp ? 1 : 0];
    while (cursor < params.size()
      and (params[cursor]->IsCompParam() != comp or params[cursor]->IsInherited
        or taken_by_keyword(std::to_address(params[cursor])))) {
      ++cursor;
    }
    out.emplace_back(cursor < params.size() ? std::to_address(params[cursor]) : nullptr);
    if (cursor < params.size() and not params[cursor]->IsVariadic()) { ++cursor; }
  }
  return out;
}

/// [CHECKED]
auto spp::analyse::utils::type_resolution::AnalyseWrittenType(
  TypeAst const &written, ScopeManager &sm, CompilerMetaData &meta,
  const SelfPolicy self) -> Shared<TypeAst> {
  // Based on the "self policy", extract the "Self" from the
  // current scope. Substituting with Self=nullptr is a no-op
  // so safe to fallthrough.
  const auto self_type = self == SelfPolicy::kSubstitute
    ? sm.CurrentScope->FindEnclosingSelfType()
    : nullptr;

  // Substitute the Self type's legitimate type in, and if a
  // substitution was not done (ie "written" did not contained
  // "Self"), then call the analysis (substitution also
  // runs the analysis), for other callers.
  auto t = self_type::SubstituteSelf(written, FromPtr(self_type.get()), *sm.CurrentScope, sm, meta);
  if (self_type == nullptr or not type_predicates::DoesTypeNameSelf(written)) {
    t->Analyse(sm, meta);
  }
  return t;
}

auto spp::analyse::utils::type_resolution::AnalyseInferredType(
  TypeAst const &written, generic_inference::Evidence &&evidence,
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  auto type = TypeAst::WithSourceSpanOf(self_type::SubstituteSelf(
    written, FromPtr(sm.CurrentScope->FindEnclosingSelfType().get()),
    *sm.CurrentScope), written);
  if (not evidence.Equations.empty() or evidence.Subject != nullptr) {
    type->LastTypePart()->InferFrom(std::move(evidence));
  }
  type->Analyse(sm, meta);
  return type;
}

/// [CHECKED]
auto spp::analyse::utils::type_resolution::ParamsBoundByArgs(
  const Span<Unique<GenericArgumentAst> const> args,
  const Span<Unique<GenericParameterAst> const> params) -> Vec<GenericParameterAst*> {
  return ParamsBoundByArgsIn(args, params);
}

auto spp::analyse::utils::type_resolution::ParamsBoundByArgs(
  const Span<Unique<GenericArgumentAst> const> args,
  const Span<GenericParameterAst* const> params) -> Vec<GenericParameterAst*> {
  return ParamsBoundByArgsIn(args, params);
}

auto spp::analyse::utils::type_resolution::ReadType(
  TypeAst const &written, ExprSubst const &sub) -> Shared<TypeAst> {
  auto out = ReadTypeOrNull(written, sub);
  return out != nullptr ? out : AstCloneShared(&written);
}

auto spp::analyse::utils::type_resolution::ReadCompTimeType(
  Shared<TypeAst> const &written, ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  if (written == nullptr or meta.CompTimeGns.IsEmpty()) { return written; }
  auto type = ReadType(*written, ExprSubst::In(*sm.CurrentScope, meta.CompTimeGns));
  type->Analyse(sm, meta);
  return type;
}

auto spp::analyse::utils::type_resolution::ReadCompDefault(
  GenericParameterAst const &param, GenericSubst bindings,
  Scope const &written_in, Scope const &read_in) -> Shared<ExpressionAst> {
  if (param.CompDefault == nullptr) { Ice(param, "optional comp parameter has no written default"); }
  return ReadComp(*param.CompDefault, ExprSubst::Across(written_in, std::move(bindings), read_in));
}

auto spp::analyse::utils::type_resolution::ReadComp(
  ExpressionAst const &written, ExprSubst const &sub) -> Shared<ExpressionAst> {
  if (auto value = ReadCompId(written, sub); value != nullptr) { return value; }
  if (auto const *const name = written.To<IdentifierAst>(); name != nullptr) {
    // A function's name means what it does where it was written, so is qualified where it would not be found.
    auto const *const sym = sub.Written->FindVarSymbol(*name);
    if (sym != nullptr and sym->Kind == scopes::VariableKind::FnMock and sub.Reading->FindVarSymbol(*name) != sym) {
      return AstCloneShared(sym->FqName());
    }
    return AstCloneShared(&written);
  }
  return expr_parts::ReadExpr(written, sub);
}

auto spp::analyse::utils::type_resolution::StampType(
  TypeAst const &type, TypeSymbol const &sym) -> void {
  // A bare generic template is not a type yet (its arguments are filled in where it is analysed), and neither is a
  // "use" of one ("Str" through the prelude's "use std::string::Str").
  if (type.StampedTypeId() != nullptr or sym.IsBareTemplate() or sym.UseTarget()->IsBareTemplate()) { return; }
  if (sym.IsGn() and sym.ParamId() == 0) { return; }

  // An identity with an unresolved part ("A[n=Buf::n]" before "Buf::n" can be read) is no identity yet: stamped, every
  // later read would key that, rather than what it resolves to by then.
  const auto id = NameTypeIdOf(sym);
  if (id == nullptr or id->HasUnresolved) { return; }
  type.StampTypeId(id);
}

auto spp::analyse::utils::type_resolution::StampComp(
  IdentifierAst const &name, VariableSymbol const &sym) -> void {
  if (name.StampedCompId() != nullptr or not sym.IsGn()) { return; }
  if (const auto param = sym.ParamId(); param != 0) { name.StampCompId(scopes::ParamCompId(param)); }
}

auto spp::analyse::utils::type_resolution::StampTypeParts(
  TypeAst const &type, Scope const &scope) -> void {
  // A nested name ("A::B") is recorded on its left-hand side, as the part walkers read it.
  if (auto const *const postfix = type.To<TypePostfixExpressionAst>(); postfix != nullptr) {
    StampTypeParts(*postfix->Lhs, scope);
    return;
  }

  // The name is looked up whole, so a namespace before it ("std::number::U8") is where it is found, not this scope
  // ("U8" here can be a "use" of it, or nothing).
  auto const *const part = type.LastTypePart();
  if (part == nullptr) { return; }
  if (not part->GnArgGroup->Args.empty()) {
    // A name written with arguments has the template it instantiates at its head, whatever the arguments become. A
    // "use" of the template is an alias here, private to this module, so the head is the template it names.
    auto const *tmpl = scope.FindHeadSymbol(type);
    if (tmpl != nullptr) { tmpl = tmpl->UseTarget(); }
    if (tmpl != nullptr and not tmpl->IsGn()) { part->StampTemplateId(scopes::NameTypeIdOf(*tmpl)); }
  }
  else if (auto const *const sym = scope.FindTypeSymbol(type); sym != nullptr) {
    StampType(*part, *sym);
  }

  // Its arguments are written here too: each type whole, each comp value's names and the types it names constants
  // through.
  for (auto const &arg : part->GnArgGroup->Args) {
    if (arg->IsTypeArg()) { StampTypeParts(*arg->TypeVal, scope); }
    else { StampCompParts(*arg->CompVal.Get(), scope); }
  }
}

auto spp::analyse::utils::type_resolution::StampPrecompiledTypes(
  ScopeManager &sm) -> void {
  // Only the concrete ones: a template ("Tup", "Var") is not a
  // type until its arguments are filled, so records nothing.
  auto const &global = *sm.GlobalScope();
  auto meta = CompilerMetaData();
  meta.Depth = asts::meta::TypeDepth::kResolve;
  using namespace asts::generate::common_types_precompiled;
  for (auto const &type : { // Todo: An "All" method to prevent drift with common types.
         BOOL, VOID, NEVER, COPY, DROP, THREAD_SAFE, CHAR, STR_VIEW,
         S8, S16, S32, S64, S128, S256, SSIZE,
         U8, U16, U32, U64, U128, U256, USIZE,
         F8, F16, F32, F64, F128
       }) {
    if (type == nullptr) { continue; }
    StampTypeParts(*type, global);

    // Named here, so linked here: the source need never name one.
    if (auto const *const sym = global.FindHeadSymbol(*type); sym != nullptr and sym->Alias != nullptr) {
      sym->Alias->Stmt->QueryTarget(*sym, *type, sm, meta);
    }
  }
}

auto spp::analyse::utils::type_resolution::StampPrecompiledTemplates(
  Scope const &global) -> void {
  // The templates a reader with no scope (a substitution, a function type's key
  // dropping its "Void" arguments, a variant's normalisation) compares against,
  // read from "TEMPLATE_SYMBOLS"; "Void" with them.
  using namespace asts::generate::common_types_precompiled;
  for (auto const &tmpl : {TUP, VAR, FUN_MOV, FUN_MUT, FUN_REF, VOID}) {
    if (tmpl != nullptr) {
      ignore = scopes::PrecompiledTemplate(*tmpl, global);
    }
  }
}

auto spp::analyse::utils::type_resolution::StampCompParts(
  ExpressionAst const &value, Scope const &scope) -> void {
  ignore = expr_parts::AnyCompPart(
    value,
    [&scope](IdentifierAst const &name) {
      if (auto const *const sym = scope.FindVarSymbol(name); sym != nullptr) { StampComp(name, *sym); }
      return false;
    },
    [&scope](TypeAst const &owner) {
      StampTypeParts(owner, scope);
      return false;
    });
}

auto spp::analyse::utils::type_resolution::RecordedArgsFor(
  GenericArgumentGroupAst const &args, GenericParameterGroupAst const &params,
  Scope const &scope, Scope const &decl_scope) -> Vec<Unique<GenericArgumentAst>> {
  auto out = Vec<Unique<GenericArgumentAst>>();
  auto const *const pack = params.GetVariadicParam();

  // Each argument names its parameter as the solver names it ("ParamsBoundByArgs"); a pack's elements stay positional,
  // after the others ("Scope::ArgsIdOf" keys them into its list).
  auto const &all_args = args.Args;
  const auto targets = ParamsBoundByArgs(all_args, params.Params);
  for (auto const &owned_param : params.Params) {
    auto *const param = owned_param.get();
    if (param == pack) {
      for (auto i = 0uz; i < all_args.size(); ++i) {
        if (targets[i] != pack) { continue; }
        out.emplace_back(all_args[i]->IsTypeArg()
          ? GenericArgumentAst::NewType(nullptr, all_args[i]->TypeVal)
          : GenericArgumentAst::NewComp(nullptr, AstCloneShared(all_args[i]->CompVal.Get())));
      }
      continue;
    }
    const auto at = genex::find(targets, param);
    auto const *const given = at != targets.end() ? all_args[static_cast<std::size_t>(at - targets.begin())].get() : nullptr;
    if (given != nullptr and given->IsTypeArg()) {
      out.emplace_back(GenericArgumentAst::NewType(param->Name, given->TypeVal));
      continue;
    }
    if (given != nullptr and given->IsCompArg()) {
      out.emplace_back(GenericArgumentAst::NewComp(param->Name, AstCloneShared(given->CompVal.Get())));
      continue;
    }

    // A default, read with the arguments before it bound.
    if (not param->IsOptional()) { continue; }
    auto bindings = scopes::BindArgs(params, out, scope);
    if (param->IsTypeParam()) {
      auto type = ReadTypeDefault(*param, std::move(bindings), decl_scope, scope);
      if (type == nullptr) { return {}; }
      out.emplace_back(GenericArgumentAst::NewType(param->Name, std::move(type)));
    }
    else {
      // Keying one can come back to it ("cls A[T, cmp n: A[T] = A[T]()]").
      const auto _depth = monomorphization::InstantiationDepth(*param->Name);
      out.emplace_back(GenericArgumentAst::NewComp(
        param->Name, ReadCompDefault(*param, std::move(bindings), decl_scope, scope)));
    }
  }
  return out;
}
