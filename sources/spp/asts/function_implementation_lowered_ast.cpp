module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.function_implementation_lowered_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_resolution;
import spp.asts.char_literal_ast;
import spp.asts.expression_ast;
import spp.asts.float_literal_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.token_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.builtins;
import spp.codegen.llvm_fn_impls;
import spp.codegen.llvm_type;
import spp.utils.numbers;
import spp.utils.strings;
import spp.utils.traits;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);
use_alias(spp::codegen::builtins, LoweredFnImpl);

SPP_MOD_BEGIN
auto spp::asts::FunctionImplementationLoweredAst::NewEmpty() -> Unique<FunctionImplementationLoweredAst> {
  // Empty AST.
  return MakeUnique<FunctionImplementationLoweredAst>(nullptr, decltype(Members)(), nullptr);
}

spp::asts::FunctionImplementationLoweredAst::~FunctionImplementationLoweredAst() = default;

auto spp::asts::FunctionImplementationLoweredAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto f = MakeUnique<FunctionImplementationLoweredAst>(
    AstClone(TokL),
    AstCloneVec(Members),
    AstClone(TokR));
  f->SetBuiltin(_Builtin);
  f->SetProtoPtr(_ProtoPtr);
  return f;
}

auto spp::asts::FunctionImplementationLoweredAst::SetProtoPtr(
  FunctionPrototypeAst *proto) -> void {
  // Non-owning: this is a back-pointer to the prototype that
  // owns this "Impl", not something to clone/free.
  _ProtoPtr = proto;
}

auto spp::asts::FunctionImplementationLoweredAst::_ValidateOperands(
  Vec<Unique<ExpressionAst>> const &args, CompilerMetaData const *meta) const -> void {
  IMPORT_UTILS;
  using codegen::builtins::CompTimeCheck;
  if (_Builtin->Check == CompTimeCheck::None or args.size() < 2) { return; }

  // Folded from a call, the operation is the call the user
  // wrote; neither this builtin nor its folded operand is
  // written there.
  auto const &operand = *args[1];
  auto const &site = meta->CompTimeCallSite != nullptr ? *meta->CompTimeCallSite : static_cast<Ast const&>(*this);
  auto const &at = meta->CompTimeCallSite != nullptr ? *meta->CompTimeCallSite : static_cast<Ast const&>(operand);

  if (_Builtin->Check == CompTimeCheck::NonZeroDivisor) {
    // The divisor has already been resolved to a literal, so
    // whether it is zero is known here. A float "0 / 0" is a
    // NaN, an invalid operation, as at run time: it is left to
    // the result check (E128).
    const auto is_float = args[0]->To<FloatLiteralAst>() != nullptr;
    const auto is_zero = comp_time_intrinsics::IsZeroDivisor(operand)
      and not (is_float and comp_time_intrinsics::IsZeroDivisor(*args[0]));
    RaiseIf<SppDivisionByZeroError>(is_zero, ERR_ARGS(site, at));
    return;
  }

  // A shift is of the first operand's type, by the second.
  const auto value = args[0]->To<IntegerLiteralAst>();
  const auto amount = operand.To<IntegerLiteralAst>();
  if (value == nullptr or amount == nullptr) { return; }
  const auto width = static_cast<std::int64_t>(*spp::utils::numbers::IntegerWidth(value->TypeOrDefault()));
  RaiseIf<SppShiftAmountOutOfBoundsError>(
    comp_time_intrinsics::IsShiftTooWide(*value, *amount), ERR_ARGS(site, at, value->Type, width));
}

auto spp::asts::FunctionImplementationLoweredAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS;
  // Use the builtin to build the llvm custom lowered code. The
  // lowering reads the prototype's own scope, so it runs before
  // the scope walk below moves the cursor off it.
  const auto ret_type = self_type::SubstituteSelf(
    *_ProtoPtr->ReturnType, sm->CurrentScope->FindEnclosingSelfType().get(),
    *sm->CurrentScope, sm, meta);

  _Builtin->LlvmImpl(sm, _ProtoPtr, meta, ctx, codegen::GetLlvmTypeOf(TypeRef::Of(*ret_type, *sm->CurrentScope), ctx));

  // Skip scopes to get back to the parent scope (skipping inner
  // scopes on the lowered function - `!intrinsic` etc).
  sm->SkipSubtree(sm->CurrentScope);
  return nullptr;
}

auto spp::asts::FunctionImplementationLoweredAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  //
  if (_Builtin->CompTimeImpl == nullptr) {
    return;
  }

  auto &lowered_cmp_code = *_Builtin->CompTimeImpl;
  auto arg_names = Vec<Shared<IdentifierAst>>{};
  auto extracted_args = Vec<Unique<ExpressionAst>>{};
  for (auto &&[name, arg] : meta->CompTimeCall.FnArgs) {
    arg_names.emplace_back(name);
    extracted_args.emplace_back(std::move(arg));
  }

  // A byte literal is a "U8", but it arrives as the char
  // literal it was written as, and every comp-time builtin
  // over "U8" takes integer literals - the cast to one threw
  // "std::bad_cast". It is read as the integer it stands for.
  for (auto &arg : extracted_args) {
    if (auto const *chr = arg->To<CharLiteralAst>(); chr != nullptr and chr->BytePrefix != nullptr) {
      const auto byte = spp::utils::strings::DecodeCharLiteral(chr->Val->TokenData) & 0xFFu;
      arg = IntegerLiteralAst::FromBigVal(spp::utils::numbers::ExactInt(byte), "u8");
    }
  }

  // A zero divisor has to be caught before the operation
  // runs. As this is the one place every comp-time builtin
  // is invoked from, all operand analysis must be fired
  // off from here.
  _ValidateOperands(extracted_args, meta);
  const auto ctx = analyse::utils::comp_time_intrinsics::CompTimeCtx{
    .Sm = sm, .Meta = meta, .GnTypeArgs = meta->CompTimeCall.GnTypeArgs, .GnCompArgs = meta->CompTimeCall.GnCompArgs};
  meta->CompTimeResult = lowered_cmp_code.Invoke(ctx, extracted_args);

  // An "_assign" builtin writes its "&mut" operand ("Assigning"):
  // the arguments go back as they were left, for the call to
  // write back to the places they came from.
  for (auto i = 0uz; i < arg_names.size(); ++i) {
    meta->CompTimeCall.FnArgs[arg_names[i]] = std::move(extracted_args[i]);
  }
}

auto spp::asts::FunctionImplementationLoweredAst::SetBuiltin(
  codegen::builtins::LoweredFnImpl const *builtin) -> void {
  // Non-owning: an entry of the static "kBuiltinFuncs".
  _Builtin = builtin;
}

auto spp::asts::FunctionImplementationLoweredAst::Builtin() const
  -> codegen::builtins::LoweredFnImpl const* {
  return _Builtin;
}

SPP_MOD_END
