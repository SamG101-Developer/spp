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
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.identifier_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.utils.ice;
import spp.utils.uid;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ObjectInitializerAst::ObjectInitializerAst(
  decltype(Type) type,
  decltype(ArgGroup) &&arg_group) :
  Type(std::move(type)),
  ArgGroup(std::move(arg_group)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->ArgGroup);
  Source.OriginalType = AstClone(Type);
}

spp::asts::ObjectInitializerAst::~ObjectInitializerAst() = default;

auto spp::asts::ObjectInitializerAst::PosStart() const -> std::size_t {
  // Use the type.
  return Source.OriginalType->PosStart();
}

auto spp::asts::ObjectInitializerAst::PosEnd() const -> std::size_t {
  // Use the argument group.
  return ArgGroup->PosEnd();
}

auto spp::asts::ObjectInitializerAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast. The constructor records the
  // type it is given as the written one, but "Type" may already be
  // the resolved type by now, so the written one is carried over.
  auto ast = MakeUnique<ObjectInitializerAst>(
    AstClone(Type),
    AstClone(ArgGroup));
  ast->Source = Source;
  return ast;
}

auto spp::asts::ObjectInitializerAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Type);
  SPP_STRING_APPEND(ArgGroup);
  SPP_STRING_END;
}

auto spp::asts::ObjectInitializerAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Get the base class symbol (no generics) and check it exists.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta->SkipTypeAnalysisGnChecks = true;
    Type->WithoutGns()->Stage7_AnalyseSemantics(sm, meta);
  }

  // Check this type isn't a borrow violation.
  common_errors::RequireNotBorrowed(*Type, *this, *Source.OriginalType, "object initializer", *sm);
  const auto named_cls_sym = sm->CurrentScope->FindHeadSymbol(*Type);

  // "Self(...)" names the class it stands for, and the
  // attribute walk below reads that class's prototype - which
  // a stand-in symbol does not carry. An unbound generic
  // parameter is prototype-less in the same way but links to
  // the dummy scope standing in for it rather than to a
  // class, so "A()" is left alone and takes the generic path.
  const auto base_cls_sym = Type->IsSelfType() and named_cls_sym != nullptr
    ? named_cls_sym->AsBound()
    : named_cls_sym;

  // If the type is a variant type, prevent instantiation.
  RaiseIf<SppObjectInitializerVariantError>(
    type_predicates::IsTypeVariant(TypeRef::ForKindCheck(*base_cls_sym, *sm->CurrentScope), *sm->CurrentScope),
    ERR_ARGS(*Source.OriginalType));

  // A zero type has exactly one value, written as the type's name
  // ("None", not "None()"). The rule is about what the author
  // wrote: a generic parameter ("A()", or a "Self" standing for
  // one) may become a zero type, and is the only way to ask for a
  // value of whatever it becomes, so it is never an error - in the
  // template, or in an instance, where it is bound to an argument.
  if (Source.IsWritten) {
    auto const *written = named_cls_sym;
    if (written != nullptr and written->IsSelf() and written->LinkedSymbol() != nullptr) {
      written = written->LinkedSymbol();
    }
    // An alias resolves to what it names; a "Self" to the type it
    // was followed to above.
    auto const *resolved = TypeRef::Of(*Type, *sm->CurrentScope).Symbol;
    if (resolved == nullptr or resolved->IsSelf()) { resolved = written; }
    RaiseIf<SppObjectInitializerZeroTypeError>(
      written != nullptr and not written->IsGn() and resolved != nullptr and resolved->IsZeroType(),
      ERR_ARGS(*this, *Source.OriginalType));
  }

  // Prepare the object initializer arguments. The type is passed
  // as written, generics and all: the class is found without
  // them, but an argument that is an overloaded call reads the
  // attribute's type through them ("MyType[T=Str](a=g())").
  {
    const auto _meta_guard = MetaGuard(meta);
    ArgGroup->InitType = Type;
    ArgGroup->Stage6_PreAnalyseSemantics(sm, meta);
  }

  // The attributes' types are what the type's arguments are inferred from: each argument's type (pointed at the
  // argument, so a conflict names where it came from rather than "<generated code>") against the declared type of the
  // attribute it initialises, its own or one it inherits ("GetAllAttrs"), read in the class's terms.
  auto equations = Vec<Tup<Shared<IdentifierAst>, Shared<TypeAst>, Shared<TypeAst>>>();
  if (not base_cls_sym->IsGn()) {
    for (auto const &[name, attr_ref, attr_scope] : type_members::GetAllAttrs(*base_cls_sym)) {
      if (attr_ref.Symbol == nullptr) { continue; }
      for (auto const &arg : ArgGroup->Args) {
        if (arg->Name == nullptr or *arg->Name != *name) { continue; }
        equations.emplace_back(
          name, arg->Val->InferType(sm, meta)->WithSourceSpanAt(*arg->Val), attr_ref.AstIn(*base_cls_sym->LinkedScope));
      }
    }
  }

  Type = type_resolution::AnalyseInferredType(*Type, {.Equations = std::move(equations)}, *sm, *meta);

  // A value of the type is made here: none of an abstract type, or one holding a "dyn" type, can be, a generic
  // parameter's included once it is bound ("T()" in an instance).
  common_errors::RequireNoDynByValue(*Type, *Source.OriginalType, "object initializer", *sm->CurrentScope, true);
  if (meta->CurrentStage >= spp::asts::meta::CompilerStage::kPreAnalyseSemantics) {
    common_errors::RequireNotAbstractByValue(*Type, *Source.OriginalType, *sm->CurrentScope, true);
  }

  // A generator cannot be initialized either.
  auto const *const gen_sym = marker_sups::FindGenSup(
    TypeRef::Of(*Type, *sm->CurrentScope), *sm->CurrentScope, *Source.OriginalType,
    [&] { return Type; }, "object initializer", false).Symbol;
  if (gen_sym != nullptr) {
    const auto gen_type = gen_sym->FqName();
    Raise<SppObjectInitializerGeneratorError>(ERR_ARGS(*Source.OriginalType, *gen_type));
  }

  const auto _meta_guard = MetaGuard(meta);
  ArgGroup->InitType = Type;
  ArgGroup->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::ObjectInitializerAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Check the memory of the object argument group.
  ArgGroup->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::ObjectInitializerAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;

  // Create an empty struct based on the llvm type - will
  // never be a borrow so always stack allocated, not a
  // pointer.
  const auto uid = "." + Uid();
  const auto type_ref = TypeRef::Of(*Type, *sm->CurrentScope).WithoutConvention();
  const auto type_sym = type_ref.Symbol;
  const auto llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);
  SPP_ASSERT(llvm_type != nullptr);

  const auto attrs = type_members::GetAllAttrs(*type_sym);

  // A type carrying no value has no value to build, so
  // prevent any code generation (or further GEPs into it).
  if (codegen::IsValuelessType(llvm_type)) { return nullptr; }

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

  // An attribute whose type carries no value ("v: T" at
  // "T=Void") has no field: the layout leaves it out
  // ("llvm_layout"), so it is given nothing, though what
  // it is given is still generated (a call returning "Void"
  // still runs).
  const auto is_valueless = [&](const std::size_t attr_index) {
    auto const &attr_ref = spp::get<1>(attrs[attr_index]);
    return attr_ref.Symbol != nullptr and codegen::IsValuelessType(codegen::GetLlvmTypeOf(attr_ref, ctx));
  };

  // The physical field order isn't the declaration order,
  // because the S++ layout re-orders the fields to minimize
  // padding, so every attribute's index has to be resolved
  // through the type's field index map.
  const auto llvm_attr_index = [&](const std::size_t attr_index) {
    return codegen::GetPhysicalFieldIndex(
      *type_sym->LlvmInfo, fat_pointer_field_count + attr_index);
  };

  // Runtime pathway.
  if (not ctx->InConstantContext) {
    // Every argument is generated up front, paired with the
    // physical field it fills, because whether the aggregate
    // as a whole is constant cannot be known until they have
    // been.
    auto arg_values = Vec<Pair<std::uint32_t, llvm::Value*>>();
    arg_values.reserve(ArgGroup->Args.size());
    for (auto const &arg : ArgGroup->Args) {
      auto val = arg->Val->Stage11_CodeGen(sm, meta, ctx);
      const auto attr_index = spp_attr_index_of(*arg);
      if (val == nullptr or is_valueless(attr_index)) { continue; }

      // An attribute whose type is a variant takes any one of
      // its member types, and the value has to be tagged and
      // widened on the way in - the same coercion a by-value
      // argument gets at a function call.
      if (auto const &attr_ref = spp::get<1>(attrs[attr_index]); attr_ref.Symbol != nullptr) {
        val = codegen::CoerceToSlot(
          val, attr_ref, arg->Val->InferTypeRef(sm, meta), *sm, "obj_init.variant" + uid, ctx);
      }

      arg_values.emplace_back(MakePair(llvm_attr_index(attr_index), val));
    }

    // If every field is filled by a constant of the right
    // type then so is the aggregate, and it can be produced
    // as a value rather than materialised.
    const auto llvm_struct_type = llvm::dyn_cast<llvm::StructType>(llvm_type);
    auto llvm_ct_fields = Vec<llvm::Constant*>(
      llvm_struct_type != nullptr ? llvm_struct_type->getNumElements() : 0uz, nullptr);
    auto all_fields_constant = llvm_struct_type != nullptr and arg_values.size() == llvm_ct_fields.size();

    if (all_fields_constant) {
      for (auto const &[index, val] : arg_values) {
        if (not llvm::isa<llvm::Constant>(val) or val->getType() != llvm_struct_type->getElementType(index)) {
          all_fields_constant = false;
          break;
        }
        llvm_ct_fields[index] = llvm::cast<llvm::Constant>(val);
      }
    }

    if (all_fields_constant and genex::all_of(llvm_ct_fields, [](auto const *f) { return f != nullptr; })) {
      return llvm::ConstantStruct::get(llvm_struct_type, llvm_ct_fields);
    }

    // Set each field value in the aggregate.
    const auto aggregate = codegen::LlvmEntryAlloca(
      llvm_type, "obj_init.aggregate" + uid, ctx);
    for (auto const &[index, val] : arg_values) {
      const auto attr_ptr = ctx->Builder.CreateStructGEP(
        llvm_type, aggregate, index, "obj_init.field" + uid);
      SPP_ASSERT(attr_ptr != nullptr);
      ctx->Builder.CreateStore(val, attr_ptr);
    }

    // Return the aggregate.
    SPP_ASSERT(aggregate != nullptr);
    return ctx->Builder.CreateLoad(llvm_type, aggregate, "obj_init.result" + uid);
  }

  // Set each field value in the constant, indexed by its
  // physical position in the struct. The vector is sized
  // by the struct rather than by the attribute count
  // (for fat pointer shifting).
  const auto struct_type = llvm::cast<llvm::StructType>(llvm_type);
  auto comp_fields = Vec<llvm::Constant*>(struct_type->getNumElements(), nullptr);
  for (auto const &arg : ArgGroup->Args) {
    const auto comp_val = arg->Val->Stage11_CodeGen(sm, meta, ctx);
    const auto attr_index = spp_attr_index_of(*arg);
    if (comp_val == nullptr or is_valueless(attr_index)) { continue; }
    comp_fields[llvm_attr_index(attr_index)] = llvm::cast<llvm::Constant>(comp_val);
  }

  // Anything the arguments did not cover - a synthesized
  // fat-pointer field, or an attribute this initializer
  // leaves out, still needs a value, because a constant has
  // to give one for every field.
  for (auto i = 0uz; i < comp_fields.size(); ++i) {
    if (comp_fields[i] != nullptr) { continue; }
    comp_fields[i] = llvm::Constant::getNullValue(
      struct_type->getElementType(static_cast<unsigned>(i)));
  }

  // Return the constant struct.
  return llvm::ConstantStruct::get(struct_type, comp_fields);
}

auto spp::asts::ObjectInitializerAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Convert the inner elements to compile-time values.
  auto cmp_elems = ObjectInitializerArgumentGroupAst::NewEmpty();
  for (auto const &elem : ArgGroup->Args) {
    elem->EvaluateCompTime(sm, meta);
    auto cmp_arg = MakeUnique<ObjectInitializerArgumentKeywordAst>(
      elem->Name, nullptr, std::move(meta->CompTimeResult));
    cmp_arg->AttrIndex = elem->AttrIndex;
    cmp_elems->Args.emplace_back(std::move(cmp_arg));
  }

  // Wrap the compile-time array value.
  meta->CompTimeResult = MakeUnique<ObjectInitializerAst>(
    Type, std::move(cmp_elems));
}

auto spp::asts::ObjectInitializerAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  // The type being initialized, held as written.
  return TypeRef::Of(*Type, *sm->CurrentScope);
}

auto spp::asts::ObjectInitializerAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  IMPORT_UTILS;
  // The initialiser names its type outright, and each
  // of its arguments is an expression in its own right.
  auto arg_group = AstClone(ArgGroup);
  for (auto const &arg : arg_group->Args) { arg->Val = AstClone(arg->Val->ReadExpr(sub)); }
  return MakeShared<ObjectInitializerAst>(
    type_resolution::ReadType(*Type, sub), std::move(arg_group));
}

auto spp::asts::ObjectInitializerAst::IsAllowedInDefault() const -> bool {
  // Check the argument group for validity of being used
  // in the default context.
  return ArgGroup->IsAllowedInDefault();
}

SPP_MOD_END
