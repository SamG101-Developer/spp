module;
#include <spp/macros.hpp>

module spp.codegen.llvm_fn;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_members;
import spp.asts.function_prototype_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.codegen.llvm_abi;
import spp.codegen.llvm_abi_signature;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_size;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_target;
import spp.codegen.llvm_type;
import spp.utils.ice;
import spp.utils.types;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, TypeAst);

namespace spp::codegen {
  /// The header every closure's environment starts with: "owns"
  /// and "drop_captures" ("ClosureEnvType").
  static auto ClosureEnvHeaderType(LlvmCtx const &ctx) -> llvm::StructType*;

  /// Whether a value of "ref" holds an "Atom" by value: is one, or has one as a field, an element or a variant
  /// member. Its bytes are then written through a "&" of it ("BorrowParamAttrs").
  static auto HoldsAtomByValue(TypeRef const &ref, analyse::scopes::Scope const &scope) -> bool;

  /// The closure type a closure's function, or a call through a value of it,
  /// was made for ("StampClosureFn", "StampClosureCall"), by the type's name.
  static constexpr char kClosureMd[] = "spp.closure";

  /// Metadata naming the closure type "ref" is, or null when it is not one.
  static auto ClosureMd(TypeRef const &ref, llvm::LLVMContext &ctx) -> llvm::MDNode*;
}

auto spp::codegen::ClosureEnvHeaderType(LlvmCtx const &ctx) -> llvm::StructType* {
  return llvm::StructType::get(
    *ctx.Context, {llvm::Type::getInt8Ty(*ctx.Context), llvm::PointerType::get(*ctx.Context, 0)});
}

auto spp::codegen::GetOrAddTargetIntoCurrentModule(
  llvm::Function const &target,
  llvm::Module &current_module)
  -> llvm::Function* {
  // Get the mangled name and check if it already declared
  // in the current module or not. Mangling uses namespaces
  // so uniqueness is guaranteed.
  const auto name = target.getName();
  if (const auto existing = current_module.getFunction(name); existing != nullptr) {
    return existing;
  }

  // Otherwise, create a matching declaration of the target
  // function in the current module for continuous reusing.
  // Its attributes come with it: an "!ffi" function has no
  // definition anywhere, so when the modules are linked this
  // declaration may be the one kept, and the "spp-ffi" marker,
  // "nounwind" or "noreturn" must not be lost with it.
  const auto mirror = llvm::Function::Create(
    target.getFunctionType(),
    llvm::Function::ExternalLinkage,
    name,
    &current_module);
  mirror->setAttributes(target.getAttributes());
  mirror->setCallingConv(target.getCallingConv());
  return mirror;
}

auto spp::codegen::FnOf(
  asts::FunctionPrototypeAst &proto, analyse::scopes::ScopeManager const &sm, LlvmCtx &ctx) -> llvm::Function* {
  if (not proto.GetLlvmFn().has_value()) {
    auto tm = sm.NewManagerAt(FromPtr(proto.GetAstScope()));
    const auto owner_ctx = proto.OwnerCtx();
    proto.GenerateLlvmDeclaration(tm, owner_ctx != nullptr ? *owner_ctx : ctx);
  }
  const auto declared = proto.GetLlvmFn();
  if (not declared.has_value() or declared->Target == nullptr) {
    spp::Ice("a function reached by codegen has no llvm declaration: " + proto.PrintSignature(""));
  }
  return GetOrAddTargetIntoCurrentModule(*declared->Target, *ctx.Module);
}

auto spp::codegen::GetOrAddGlobalIntoCurrentModule(
  llvm::GlobalVariable const &target,
  llvm::Module &current_module)
  -> llvm::GlobalVariable* {
  // Mangling is namespace qualified, so the name identifies
  // the constant across every module.
  const auto name = target.getName();
  if (const auto existing = current_module.getGlobalVariable(name, true); existing != nullptr) {
    return existing;
  }

  // Otherwise declare it here. The initializer stays with the
  // module that defines it, as repeating it would give the program
  // two definitions of one symbol. This is a bare external
  // declaration for the linker to resolve.
  const auto declaration = new llvm::GlobalVariable(
    current_module, target.getValueType(), target.isConstant(), llvm::GlobalValue::ExternalLinkage,
    nullptr, name);
  declaration->setAlignment(target.getAlign());
  return declaration;
}

auto spp::codegen::LoadGlobalConstant(
  LlvmVarSymbolInfo const &info, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  // Declared here if it was defined in another module, and read
  // as its symbol's type when its initializer has another shape.
  const auto global_var = GetOrAddGlobalIntoCurrentModule(
    *llvm::cast<llvm::GlobalVariable>(info.Alloca), *ctx.Module);
  const auto value_type = info.ValueType != nullptr ? info.ValueType : global_var->getValueType();
  return ctx.Builder.CreateLoad(value_type, global_var, name);
}

auto spp::codegen::BuildFnValue(
  LlvmFnWrapper const &target, TypeRef const &fn_sup,
  LlvmCtx &ctx) -> llvm::Constant* {
  // The thunk takes the environment pointer and drops it, then
  // forwards everything else to the function, each value in the
  // form the function's convention takes ("EmitAbiCall"). One
  // function can be the value of two function types, which are
  // two types to call it as, so the thunk is per type.
  const auto llvm_mod = ctx.Module.get();
  const auto callee = GetOrAddTargetIntoCurrentModule(*target.Target, *llvm_mod);
  const auto ptr_ty = llvm::PointerType::get(*ctx.Context, 0);
  const auto thunk_name = callee->getName().str() + std::format(".as_value.{:08x}", CfiFnType(fn_sup));

  auto thunk = llvm_mod->getFunction(thunk_name);
  if (thunk == nullptr) {
    auto thunk_param_tys = spp::Vec<llvm::Type*>{ptr_ty};
    for (auto const &param : target.Signature.Params) { thunk_param_tys.push_back(param.Value); }

    thunk = llvm::Function::Create(
      llvm::FunctionType::get(target.Signature.Ret.Value, thunk_param_tys, false),
      llvm::GlobalValue::InternalLinkage, thunk_name, llvm_mod);
    StampCfiFn(*thunk, fn_sup);
    const auto guard = llvm::IRBuilderBase::InsertPointGuard(ctx.Builder);
    ctx.Builder.SetInsertPoint(llvm::BasicBlock::Create(*ctx.Context, "entry", thunk));
    ctx.Builder.SetCurrentDebugLocation(llvm::DebugLoc());
    auto forwarded = spp::Vec<llvm::Value*>();
    for (auto &arg : thunk->args()) {
      if (arg.getArgNo() > 0) { forwarded.push_back(&arg); }
    }

    const auto result = EmitAbiCall(callee, target.Signature, forwarded, {}, ctx);
    if (result == nullptr) { ctx.Builder.CreateRetVoid(); }
    else { ctx.Builder.CreateRet(result); }
  }

  llvm::Constant *const fields[] = {thunk, llvm::ConstantPointerNull::get(ptr_ty)};
  return llvm::ConstantStruct::get(FatPtrType(ctx), fields);
}

auto spp::codegen::SppcMallocFn(LlvmCtx const &ctx) -> llvm::Function* {
  const auto fn_ty = llvm::FunctionType::get(
    llvm::PointerType::get(*ctx.Context, 0), {TargetSizeType(*ctx.Context)}, false);
  return llvm::cast<llvm::Function>(ctx.Module->getOrInsertFunction("sppc_malloc", fn_ty).getCallee());
}

auto spp::codegen::SppcFreeFn(LlvmCtx const &ctx) -> llvm::Function* {
  return llvm::cast<llvm::Function>(ctx.Module->getOrInsertFunction("sppc_free", DropFnType(ctx)).getCallee());
}

auto spp::codegen::DropFnType(LlvmCtx const &ctx) -> llvm::FunctionType* {
  return llvm::FunctionType::get(llvm::Type::getVoidTy(*ctx.Context), {llvm::PointerType::get(*ctx.Context, 0)}, false);
}

auto spp::codegen::ClosureEnvType(
  Vec<llvm::Type*> const &capture_tys, const StrView name,
  LlvmCtx const &ctx) -> llvm::StructType* {
  // The header first ("owns", "drop_captures"), then the captures in order.
  auto fields = Vec<llvm::Type*>(ClosureEnvHeaderType(ctx)->elements());
  fields.append_range(capture_tys);
  return llvm::StructType::create(*ctx.Context, fields, name, false);
}

auto spp::codegen::BorrowParamAttrs(
  TypeRef const &pointee, const bool is_mut, const bool is_self, analyse::scopes::Scope const &scope,
  LlvmCtx const &ctx) -> FnParamAttrs {
  const auto llvm_pointee = GetLlvmTypeOf(pointee, ctx);
  return FnParamAttrs{
    .IsBorrow = true, .IsMut = is_mut, .ReadOnly = not is_mut and not is_self and not HoldsAtomByValue(pointee, scope),
    .Pointee = llvm_pointee != nullptr and llvm_pointee->isSized() ? llvm_pointee : nullptr};
}

auto spp::codegen::HoldsAtomByValue(TypeRef const &ref, analyse::scopes::Scope const &scope) -> bool {
  using analyse::utils::type_members::GetAllAttrs;
  using analyse::utils::type_members::VariantMemberRefs;
  if (ref.IsBorrowed() or ref.Symbol == nullptr) { return false; }
  if (ref.IsA(*asts::generate::common_types_precompiled::ATOM, scope)) { return true; }
  const auto holds = [&](auto const &refs) {
    return genex::any_of(refs, [&](TypeRef const &part) { return HoldsAtomByValue(part, scope); });
  };
  switch (ShapeOf(ref, scope)) {
    case TypeShape::Array: return HoldsAtomByValue(ref.Symbol->AsBound()->TypeArgRef("T"), scope);
    case TypeShape::Tuple: return holds(ref.Symbol->AsBound()->TypeArgRefs());
    case TypeShape::Variant: return holds(VariantMemberRefs(ref, scope));
    case TypeShape::Struct: {
      auto attrs = Vec<TypeRef>();
      for (auto const &attr : GetAllAttrs(*ref.Symbol->AsBound())) { attrs.emplace_back(spp::get<1>(attr)); }
      return holds(attrs);
    }
    default: return false;
  }
}

auto spp::codegen::ApplyFnAttrs(llvm::Function &fn, Vec<FnParamAttrs> const &params, const unsigned first) -> void {
  auto const &dl = fn.getParent()->getDataLayout();
  for (auto i = 0u; i < params.size(); ++i) {
    auto const &param = params[i];
    const auto j = first + i;
    fn.addParamAttr(j, llvm::Attribute::NoUndef);

    // A borrow lowered to something other than a pointer (a "dyn" type's "{data, vtable}" pair, "FatPtrType"):
    // the pointer attributes have nothing to apply to.
    if (not param.IsBorrow or not fn.getArg(j)->getType()->isPointerTy()) { continue; }
    fn.addParamAttr(j, llvm::Attribute::NonNull);

    // A "&mut" is the only way to its place while the call runs: the checker refuses any call given two ways to one
    // place where one is "&mut" (by place identity, a call or index step overlapping its whole position, and every
    // loan held), which is what "noalias" asks of the callee.
    if (param.IsMut) { fn.addParamAttr(j, llvm::Attribute::NoAlias); }
    else if (param.ReadOnly) { fn.addParamAttr(j, llvm::Attribute::ReadOnly); }

    // A borrow is always to a value laid out as its type: every load and store through it already claims the type's
    // ABI alignment, so "align" says it up front, for the callee before any of them (and where it is not inlined).
    // Variant payloads are built to their widest member's alignment (up to 16 bytes), and no layout packs fields.
    if (param.Pointee != nullptr) {
      fn.addDereferenceableParamAttr(j, dl.getTypeAllocSize(param.Pointee).getFixedValue());
      fn.addParamAttr(j, llvm::Attribute::getWithAlignment(fn.getContext(), dl.getABITypeAlign(param.Pointee)));
    }
  }

  // "noundef" is meaningless on a "void" return (there is no value to be undefined), and llvm rejects it outright.
  if (not fn.getReturnType()->isVoidTy()) { fn.addRetAttr(llvm::Attribute::NoUndef); }
}

auto spp::codegen::EmitFnReturn(llvm::Value *const value, LlvmCtx &ctx) -> void {
  if (ctx.Builder.GetInsertBlock()->getParent()->getReturnType()->isVoidTy()) { ctx.Builder.CreateRetVoid(); }
  else if (value != nullptr) { ctx.Builder.CreateRet(value); }
  else { ctx.Builder.CreateUnreachable(); }
}

auto spp::codegen::EmitNewClosureEnv(
  llvm::StructType *const env_ty, const bool on_heap, llvm::Function *const drop_captures,
  llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  // The stack, unless the environment may outlive this frame.
  auto env = static_cast<llvm::Value*>(nullptr);
  if (not on_heap) {
    env = LlvmEntryAlloca(env_ty, name + ".alloca", ctx);
  }
  else {
    const auto size = ctx.Module->getDataLayout().getTypeAllocSize(env_ty).getFixedValue();
    env = ctx.Builder.CreateCall(
      SppcMallocFn(ctx), {llvm::ConstantInt::get(TargetSizeType(*ctx.Context), size)}, name + ".heap");
  }

  // Record where it lives, and what drops its captures, once:
  // whatever frees or drops a closure's environment reads them
  // there ("EmitReleaseClosureEnv", "EmitDropClosureEnv").
  const auto ptr_ty = ctx.Builder.getPtrTy();
  ctx.Builder.CreateStore(llvm::ConstantInt::get(llvm::Type::getInt8Ty(*ctx.Context), on_heap ? 1 : 0), env);
  ctx.Builder.CreateStore(
    drop_captures != nullptr
      ? static_cast<llvm::Value*>(drop_captures)
      : static_cast<llvm::Value*>(llvm::ConstantPointerNull::get(ptr_ty)),
    ctx.Builder.CreateStructGEP(ClosureEnvHeaderType(ctx), env, 1, name + ".drop_captures"));
  return env;
}

auto spp::codegen::ClosureEnvCaptureIndex(
  const std::size_t i) -> unsigned {
  // Past the header ("owns", "drop_captures").
  return static_cast<unsigned>(i + 2);
}

auto spp::codegen::EmitReleaseClosureEnv(
  llvm::Value *const env, LlvmCtx &ctx) -> void {
  // A closure capturing nothing has no environment; one whose
  // environment is on the stack does not own it. Only the rest
  // are freed. The header is the first byte, so this needs no
  // knowledge of which closure the environment belongs to.
  auto &builder = ctx.Builder;
  const auto fn = builder.GetInsertBlock()->getParent();
  const auto check_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.check", fn);
  const auto free_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.free", fn);
  const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.done", fn);
  builder.CreateCondBr(builder.CreateIsNull(env, "closure.env.is_null"), done_bb, check_bb);

  builder.SetInsertPoint(check_bb);
  const auto owned = builder.CreateLoad(llvm::Type::getInt8Ty(*ctx.Context), env, "closure.env.owned");
  builder.CreateCondBr(builder.CreateIsNotNull(owned, "closure.env.is_owned"), free_bb, done_bb);

  builder.SetInsertPoint(free_bb);
  builder.CreateCall(SppcFreeFn(ctx), {env});
  builder.CreateBr(done_bb);

  builder.SetInsertPoint(done_bb);
}

auto spp::codegen::EmitDropClosureEnv(
  llvm::Value *const env, LlvmCtx &ctx) -> void {
  // A closure capturing nothing has no environment, and one
  // whose captures need nothing has no destructor in its header.
  // The rest have their captures dropped before the storage holding them is freed.
  auto &builder = ctx.Builder;
  const auto fn = builder.GetInsertBlock()->getParent();
  const auto read_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.drop.read", fn);
  const auto call_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.drop.call", fn);
  const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, "closure.env.drop.done", fn);
  builder.CreateCondBr(builder.CreateIsNull(env, "closure.env.drop.is_null"), done_bb, read_bb);

  builder.SetInsertPoint(read_bb);
  const auto ptr_ty = ctx.Builder.getPtrTy();
  const auto drop_captures = builder.CreateLoad(
    ptr_ty, builder.CreateStructGEP(ClosureEnvHeaderType(ctx), env, 1, "closure.env.drop_captures.ptr"),
    "closure.env.drop_captures");
  builder.CreateCondBr(builder.CreateIsNotNull(drop_captures, "closure.env.has_drop"), call_bb, done_bb);

  builder.SetInsertPoint(call_bb);
  builder.CreateCall(DropFnType(ctx), drop_captures, {env}, CfiClosureEnvDropCallBundles(ctx));
  builder.CreateBr(done_bb);

  builder.SetInsertPoint(done_bb);
  EmitReleaseClosureEnv(env, ctx);
}

auto spp::codegen::ClosureMd(
  TypeRef const &ref, llvm::LLVMContext &ctx) -> llvm::MDNode* {
  // A closure's type is named "$closure<uid>", unique in the compile.
  if (ref.Symbol == nullptr or ref.Symbol->Kind != analyse::scopes::TypeKind::ClosureMock) { return nullptr; }
  return llvm::MDNode::get(ctx, {llvm::MDString::get(ctx, ref.Symbol->Name->Name)});
}

auto spp::codegen::StampClosureFn(
  llvm::Function &fn, TypeRef const &closure) -> void {
  if (const auto md = ClosureMd(closure, fn.getContext()); md != nullptr) { fn.setMetadata(kClosureMd, md); }
}

auto spp::codegen::StampClosureCall(
  llvm::CallBase &call, TypeRef const &callee) -> void {
  if (const auto md = ClosureMd(callee, call.getContext()); md != nullptr) { call.setMetadata(kClosureMd, md); }
}

auto spp::codegen::DirectClosureCalls(
  llvm::Module &llvm_mod) -> void {
  // Each closure type's function; null for one emitted more than once (a
  // cloned closure), whose calls cannot tell which they reach.
  const auto closure_name = [](llvm::MDNode const &md) {
    return llvm::cast<llvm::MDString>(md.getOperand(0))->getString().str();
  };
  auto targets = Map<Str, llvm::Function*>();
  for (auto &fn : llvm_mod) {
    if (const auto md = fn.getMetadata(kClosureMd); md != nullptr) {
      const auto [it, fresh] = targets.try_emplace(closure_name(*md), &fn);
      if (not fresh) { it->second = nullptr; }
      fn.setMetadata(kClosureMd, nullptr);
    }
  }

  // The stamped calls, collected first, as a call losing its "kcfi" bundle is
  // replaced by a new one. A direct call needs no type check: it can reach
  // nothing else.
  auto calls = Vec<llvm::CallBase*>();
  for (auto &fn : llvm_mod) {
    for (auto &inst : llvm::instructions(fn)) {
      if (inst.getMetadata(kClosureMd) != nullptr) { calls.emplace_back(llvm::cast<llvm::CallBase>(&inst)); }
    }
  }
  for (auto *call : calls) {
    const auto it = targets.find(closure_name(*call->getMetadata(kClosureMd)));
    call->setMetadata(kClosureMd, nullptr);
    if (it == targets.end() or it->second == nullptr or not call->isIndirectCall()) { continue; }
    if (it->second->getFunctionType() != call->getFunctionType()) { continue; }

    const auto direct = llvm::CallBase::removeOperandBundle(call, llvm::LLVMContext::OB_kcfi, call->getIterator());
    if (direct != call) {
      direct->copyMetadata(*call);
      direct->takeName(call);
      call->replaceAllUsesWith(direct);
      call->eraseFromParent();
    }
    direct->setCalledFunction(it->second);
  }
}
