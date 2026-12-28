module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.object_initializer_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.utils.ice;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Have the attributes of the class "cls_sym" is worked out, to build a value
  /// of it at "site": it can't be while they are being worked out (E3).
  static auto RequireFieldsOf(
    TypeSymbol const &cls_sym, Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;
}

auto spp::asts::RequireFieldsOf(
  TypeSymbol const &cls_sym, Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  // A parameter's stand-in class has none.
  if (cls_sym.IsGn() or cls_sym.LinkedScope == nullptr) { return; }
  if (not analyse::utils::monomorphization::TreeOnRead().has_value()) { return; }
  const auto cls = AstAs<ClassPrototypeAst>(cls_sym.LinkedScope->AstNode);
  if (cls != nullptr) { cls->RequireFields(site, sm, meta); }
}

SPP_MOD_BEGIN
spp::asts::ObjectInitializerAst::ObjectInitializerAst(
  Shared<TypeAst> type,
  decltype(ArgGroup) &&arg_group) :
  Type(std::move(type)),
  ArgGroup(std::move(arg_group)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->ArgGroup);
}

spp::asts::ObjectInitializerAst::~ObjectInitializerAst() = default;

auto spp::asts::ObjectInitializerAst::PosStart() const -> std::size_t {
  // Use the type.
  return Type.Written->PosStart();
}

auto spp::asts::ObjectInitializerAst::PosEnd() const -> std::size_t {
  // Use the argument group.
  return ArgGroup->PosEnd();
}

auto spp::asts::ObjectInitializerAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<ObjectInitializerAst>(
    Type.Written,
    AstClone(ArgGroup));
  ast->Type = Type.Clone();
  ast->IsWritten = IsWritten;
  return ast;
}

auto spp::asts::ObjectInitializerAst::ToString() const -> Str {
  // By the type it resolved to, as a comp argument is keyed by its text.
  SPP_STRING_START;
  SPP_STRING_APPEND(Type.Get());
  SPP_STRING_APPEND(ArgGroup);
  SPP_STRING_END;
}

auto spp::asts::ObjectInitializerAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  auto const &written_type = *Type.Written;

  // Get the base class symbol (no generics) and check it exists.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.SkipTypeAnalysisGnChecks = true;
    written_type.WithoutGns()->Stage7_AnalyseSemantics(sm, meta);
  }

  // Check this type isn't a borrow violation.
  common_errors::RequireNotBorrowed(written_type, *this, written_type, "object initializer", sm);
  const auto named_cls_sym = sm.CurrentScope->FindHeadSymbol(written_type);

  // "Self(...)" names the class it stands for, and the
  // attribute walk below reads that class's prototype - which
  // a stand-in symbol does not carry. An unbound generic
  // parameter is prototype-less in the same way but links to
  // the dummy scope standing in for it rather than to a
  // class, so "A()" is left alone and takes the generic path.
  const auto base_cls_sym = written_type.IsSelfType() and named_cls_sym != nullptr
    ? named_cls_sym->AsBound()
    : named_cls_sym;

  // If the type is a variant type, prevent instantiation.
  RaiseIf<SppObjectInitializerVariantError>(
    type_predicates::IsTypeVariant(TypeRef::ForKindCheck(*base_cls_sym, *sm.CurrentScope), *sm.CurrentScope),
    ERR_ARGS(written_type));

  // A zero type has exactly one value, written as the type's name
  // ("None", not "None()"). The rule is about what the author
  // wrote: a generic parameter ("A()", or a "Self" standing for
  // one) may become a zero type, and is the only way to ask for a
  // value of whatever it becomes, so it is never an error - in the
  // template, or in an instance, where it is bound to an argument.
  if (IsWritten) {
    auto const *written = named_cls_sym;
    if (written != nullptr and written->IsSelf() and written->LinkedSymbol() != nullptr) {
      written = written->LinkedSymbol();
    }
    // An alias resolves to what it names; a "Self" to the type it
    // was followed to above.
    auto const *resolved = TypeRef::Of(written_type, *sm.CurrentScope).Symbol;
    if (resolved == nullptr or resolved->IsSelf()) { resolved = written; }
    RaiseIf<SppObjectInitializerZeroTypeError>(
      written != nullptr and not written->IsGn() and resolved != nullptr and resolved->IsZeroType(),
      ERR_ARGS(*this, written_type));
  }

  RequireFieldsOf(*base_cls_sym, *this, sm, meta);

  // Prepare the object initializer arguments. The type is passed
  // as written, generics and all: the class is found without
  // them, but an argument that is an overloaded call reads the
  // attribute's type through them ("MyType[T=Str](a=g())").
  {
    const auto _meta_guard = MetaGuard(meta);
    ArgGroup->InitType = Type.Written;
    ArgGroup->Stage6_PreAnalyseSemantics(sm, meta);
  }

  // The attributes' types are what the type's arguments are inferred from: each argument's type (pointed at the
  // argument, so a conflict names where it came from rather than "<generated code>") against the declared type of the
  // attribute it initialises, its own or one it inherits ("GetAllAttrs"), read in the class's terms.
  auto equations = Vec<Pair<Shared<TypeAst>, Shared<TypeAst>>>();
  if (not base_cls_sym->IsGn()) {
    for (auto const &[name, attr_ref, attr_scope] : type_members::GetAllAttrs(*base_cls_sym)) {
      if (attr_ref.Symbol == nullptr) { continue; }
      for (auto const &arg : ArgGroup->Args) {
        if (arg->Name == nullptr or *arg->Name != *name) { continue; }
        equations.emplace_back(
          arg->Val->InferType(sm, meta)->WithSourceSpanAt(*arg->Val), attr_ref.AstIn(*base_cls_sym->LinkedScope));
      }
    }
  }

  const auto type = type_resolution::AnalyseInferredType(written_type, {.Equations = std::move(equations)}, sm, meta);

  // A value of the type is made here: none of an abstract type, or one holding a "dyn" type, can be, a generic
  // parameter's included once it is bound ("T()" in an instance).
  common_errors::RequireHoldableByValue(
    *type, written_type, "object initializer", *sm.CurrentScope, meta, true);

  // A generator cannot be initialized either.
  auto const *const gen_sym = marker_sups::FindGenSup(
    TypeRef::Of(*type, *sm.CurrentScope), *sm.CurrentScope, written_type,
    [&] { return type; }, "object initializer", false).Symbol;
  if (gen_sym != nullptr) {
    const auto gen_type = gen_sym->FqName();
    Raise<SppObjectInitializerGeneratorError>(ERR_ARGS(written_type, *gen_type));
  }

  // A "NonNull" left null by the zero filling of the attributes left out ("Holder()", "Arr[Rc[X], 2]()"). Checked
  // where the author wrote the initializer, so the error names what they asked for; an "..other" fills them all.
  if (IsWritten and ArgGroup->GetAutoFillArg() == nullptr) {
    auto given = Vec<IdentifierAst const*>();
    for (auto const *arg : ArgGroup->GetNonAutoFillArgs()) {
      if (not arg->IsCompilerGenerated and arg->Name != nullptr) { given.emplace_back(arg->Name.get()); }
    }
    common_errors::RequireNoZeroedNonNull(*type, written_type, given, *this, *sm.CurrentScope);
  }

  const auto _meta_guard = MetaGuard(meta);
  Type.ResolveAs(type);
  ArgGroup->InitType = type;
  ArgGroup->IsWritten = IsWritten;
  ArgGroup->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::ObjectInitializerAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the memory of the object argument group, each argument
  // moved into the object in order.
  const auto _build = analyse::utils::memory_state::ValueBuild(*sm.CurrentScope);
  ArgGroup->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::ObjectInitializerAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  // Create an empty struct based on the llvm type - will
  // never be a borrow so always stack allocated, not a
  // pointer.
  const auto type_ref = Type.In(*sm.CurrentScope).WithoutConvention();
  const auto type_sym = type_ref.Symbol;
  const auto llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);
  SPP_ASSERT(llvm_type != nullptr);

  const auto attrs = type_members::GetAllAttrs(*type_sym);

  // Types with no attributes have nothing to fill in, so
  // they initialize to their zero value. This covers the
  // compiler-known primitives (which don't even lower to
  // structs) and the fat pointer types. Also the base
  // cases for the recursive default initialization.
  if (attrs.empty()) { return llvm::Constant::getNullValue(llvm_type); }

  // A class superimposing "Gen"/"GenOnce"/a "FunXXX" gets
  // that interface's fat-pointer fields prepended ahead of
  // its own declared attributes. An object initializer only
  // ever fills in the class's own attributes, never the
  // synthesized fields, so every declared index has to be
  // shifted past them.
  const auto fat_pointer_field_count = type_members::GetSuperimposedFatPointerFieldCount(
    *type_sym);

  // Where an argument's attribute sits in the type's own
  // declaration order: stage 7 records it on every argument
  // ("ObjectInitializerArgumentAst::AttrIndex"), as two base
  // classes may share a name.
  const auto spp_attr_index_of = [](ObjectInitializerArgumentAst const &arg) {
    SPP_ASSERT(arg.AttrIndex.has_value());
    return *arg.AttrIndex;
  };

  // The physical field order isn't the declaration order,
  // because the S++ layout re-orders the fields to minimize
  // padding, so every attribute's index has to be resolved
  // through the type's field index map.
  const auto llvm_attr_index = [&](const std::size_t attr_index) {
    return codegen::GetPhysicalFieldIndex(
      *type_sym->LlvmInfo, fat_pointer_field_count + attr_index);
  };

  // Each argument is generated, paired with the physical
  // field it fills.
  auto fields = Vec<Pair<unsigned, llvm::Value*>>();
  fields.reserve(ArgGroup->Args.size());
  auto held = codegen::HeldParts(ctx);
  for (auto const &arg : ArgGroup->Args) {
    auto val = held.Hold(*arg->Val, arg->Val->Stage11_CodeGen(sm, meta, ctx), meta);
    const auto attr_index = spp_attr_index_of(*arg);
    if (val == nullptr) { continue; }

    // An attribute whose type is a variant takes any one of its member types, and the value has to be tagged and
    // widened on the way in - the same coercion a by-value argument gets at a function call. A constant's is built
    // in place ("cmp h: Holder = Holder(o=Some(val=5))" holds an "Opt", not a bare "Some").
    if (auto const &attr_ref = spp::get<1>(attrs[attr_index]); attr_ref.Symbol != nullptr) {
      val = codegen::CoerceToSlot(
        val, attr_ref, arg->Val->InferTypeRef(sm, meta), sm, "obj_init.variant", ctx);
    }
    fields.emplace_back(llvm_attr_index(attr_index), val);
  }

  // A constant object where it can be one, else built in a stack slot ("BuildAggregateInMemory").
  return codegen::BuildAggregateInMemory(llvm_type, std::move(fields), "obj_init", ctx);
}

auto spp::asts::ObjectInitializerAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Convert the inner elements to compile-time values.
  auto cmp_elems = ObjectInitializerArgumentGroupAst::NewEmpty();
  for (auto const &elem : ArgGroup->Args) {
    elem->EvaluateCompTime(sm, meta);
    SPP_ASSERT(meta.CompTimeResult != nullptr);
    auto cmp_arg = MakeUnique<ObjectInitializerArgumentKeywordAst>(
      elem->Name, nullptr, std::move(meta.CompTimeResult));
    cmp_arg->AttrIndex = elem->AttrIndex;
    cmp_elems->Args.emplace_back(std::move(cmp_arg));
  }

  // Wrap the compile-time array value.
  meta.CompTimeResult = MakeUnique<ObjectInitializerAst>(
    Type.Get(), std::move(cmp_elems));
}

auto spp::asts::ObjectInitializerAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &) -> TypeRef {
  // The type being initialized.
  return Type.In(*sm.CurrentScope);
}

auto spp::asts::ObjectInitializerAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  IMPORT_UTILS;
  // The initialiser names its type outright, and each
  // of its arguments is an expression in its own right.
  auto arg_group = AstClone(ArgGroup);
  for (auto const &arg : arg_group->Args) { arg->Val = AstClone(arg->Val->ReadExpr(sub)); }
  return MakeShared<ObjectInitializerAst>(
    type_resolution::ReadType(*Type.Get(), sub), std::move(arg_group));
}

SPP_MOD_END
