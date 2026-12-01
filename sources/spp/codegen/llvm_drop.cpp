module;
#include <spp/macros.hpp>

module spp.codegen.llvm_drop;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.uid;
import genex;
import llvm;

use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);

auto spp::codegen::EmitDrop(
  analyse::scopes::TypeRef const &type,
  llvm::Value *ptr,
  analyse::scopes::ScopeManager *sm,
  asts::meta::CompilerMetaData *meta,
  LlvmCtx *ctx,
  Vec<Vec<spp::utils::InternedId>> const &moved,
  Vec<Vec<spp::utils::InternedId>> const &taken_apart)
  -> void {
  //
  using analyse::utils::drop_utils::FindDropOverload;
  using analyse::utils::drop_utils::NeedsDrop;
  using analyse::utils::type_members::GetAllParts;
  using analyse::utils::type_members::VariantMemberRefs;
  using analyse::utils::type_predicates::IsTypeArray;
  using analyse::utils::type_predicates::IsTypeCompTimeIndexable;
  using analyse::utils::type_predicates::IsTypeVariant;

  // Destroying a value that owns nothing is a no-op;
  // an "S32" local, or a struct built only from them,
  // leaves no instructions behind at all.
  if (not NeedsDrop(type, *sm, meta)) { return; }
  auto const &type_sym = *type.Symbol;

  // Moved out whole: nothing of it is left here.
  if (genex::any_of(moved, [](auto const &path) { return path.empty(); })) { return; }

  const auto uid = "." + spp::utils::Uid();

  // A generator is a bare coroutine handle, not a struct: destroying it means destroying the frame it refers
  // to. Nothing else frees that frame - a coroutine that ran to completion is parked on its final suspend and
  // one abandoned part-way is parked mid-body, and both hold their frame until someone destroys them. The
  // values the frame still owns are dropped by its own destroy edge, at the "gen" it is parked on.
  if (moved.empty() and analyse::utils::type_predicates::IsTypeGenerator(type, *sm->CurrentScope)) {
    const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
    const auto handle = ctx->Builder.CreateLoad(ptr_ty, ptr, "drop.gen.handle" + uid);

    // A handle is null only if it was never assigned one; destroying that would fault.
    const auto func = ctx->Builder.GetInsertBlock()->getParent();
    const auto live_bb = llvm::BasicBlock::Create(*ctx->Context, "drop.gen.live" + uid, func);
    const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "drop.gen.done" + uid, func);
    ctx->Builder.CreateCondBr(ctx->Builder.CreateIsNotNull(handle, "drop.gen.ok" + uid), live_bb, done_bb);

    ctx->Builder.SetInsertPoint(live_bb);
    const auto coro_destroy = llvm::Intrinsic::getOrInsertDeclaration(
      ctx->Module.get(), llvm::Intrinsic::coro_destroy);
    ctx->Builder.CreateCall(
      coro_destroy, {handle}, CfiGenCallBundles(type, CoroEdge::Destroy, ctx));
    ctx->Builder.CreateBr(done_bb);
    ctx->Builder.SetInsertPoint(done_bb);
    return;
  }

  // The type's own destructor runs before its attributes
  // are destroyed, because it is still free to read them -
  // unless the value was taken apart.
  const auto own_drop = genex::none_of(taken_apart, [](auto const &path) { return path.empty(); });
  if (const auto drop_proto = own_drop ? FindDropOverload(type_sym, *sm, meta) : nullptr; drop_proto != nullptr) {
    if (not moved.empty()) {
      spp::Ice("a value of " + type_sym.FqName()->ToString() + ", with its own destructor, is destroyed with a part missing");
    }

    // A "drop" reached only through this path may not have
    // been declared yet, because nothing in the source
    // ever called it. Declare it into the module that owns
    // its definition, exactly as a written call site would.
    // Declared from its own scope, where its signature's names ("self: Self", a substitution's bindings) resolve.
    if (drop_proto->GetLlvmFn() == nullptr) {
      const auto owner_ctx = drop_proto->OwnerCtx();
      auto tm = sm->NewManagerAt(drop_proto->GetDeclarationScope());
      drop_proto->GenerateLlvmDeclaration(&tm, meta, owner_ctx != nullptr ? owner_ctx : ctx);
    }

    if (drop_proto->GetLlvmFn() != nullptr) {
      const auto drop_func = GetOrAddTargetIntoCurrentModule(
        *drop_proto->GetLlvmFn()->Target, *ctx->Module);

      // Destroying a value consumes it, so "drop" takes "self"
      // by move, which lowers to the value itself rather than
      // to a pointer to it. The value is loaded out of the
      // storage this is destroying through, as what "drop"
      // takes: its own "self" parameter's type, which a "self"
      // by move always has. "type_sym" may be a bound generic
      // parameter, which names no layout of its own.
      const auto self_ty = drop_proto->GetLlvmFn()->Target->getFunctionType()->getParamType(0);
      const auto self_val = ctx->Builder.CreateLoad(self_ty, ptr, "drop.self" + uid);
      ctx->Builder.CreateCall(drop_func, {self_val});
    }
    return;
  }

  // A variant holds one member at a time, behind its tag, so the payload is destroyed as whichever member the
  // tag names; a member that owns nothing goes straight to the end. A part moved out of it was moved through the
  // member it held there ("type_members::VariantMemberStep"), so the paths under a member go to that member.
  if (IsTypeVariant(type, *sm->CurrentScope)) {
    const auto variant_ty = GetLlvmTypeOf(type.WithoutConvention(), ctx);
    const auto func = ctx->Builder.GetInsertBlock()->getParent();
    const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "drop.var.done" + uid);
    const auto members = VariantMemberRefs(type, *sm->CurrentScope);
    const auto tag = LoadVariantTag(ptr, variant_ty, members.size(), "drop.var.tag" + uid, ctx);
    const auto dispatch = ctx->Builder.CreateSwitch(tag, done_bb);
    for (auto i = 0uz; i < members.size(); ++i) {
      if (not NeedsDrop(members[i], *sm, meta)) { continue; }
      const auto member_bb = llvm::BasicBlock::Create(*ctx->Context, "drop.var.member" + uid, func);
      dispatch->addCase(llvm::ConstantInt::get(GetVariantTagType(ctx), i), member_bb);
      ctx->Builder.SetInsertPoint(member_bb);
      const auto payload = GetVariantPayloadPtr(ptr, variant_ty, "drop.var.payload" + uid, ctx);
      const auto step = analyse::utils::type_members::VariantMemberStep(members[i]);
      const auto under_member = [&](Vec<Vec<spp::utils::InternedId>> const &paths) {
        auto out = Vec<Vec<spp::utils::InternedId>>();
        for (auto const &path : paths) {
          if (not path.empty() and path.front() == step) { out.emplace_back(path.begin() + 1, path.end()); }
        }
        return out;
      };
      EmitDrop(members[i], payload, sm, meta, ctx, under_member(moved), under_member(taken_apart));
      ctx->Builder.CreateBr(done_bb);
    }
    done_bb->insertInto(func);
    ctx->Builder.SetInsertPoint(done_bb);
    return;
  }

  const auto elem_ty = GetLlvmTypeOf(type.WithoutConvention(), ctx);

  // A bound generic parameter stands for its argument: the symbol keeps the parameter's name ("T"), which is not a
  // name the checks below can read a tuple or an array off. "NeedsDrop" resolves through for the same reason.
  auto const *const bare_sym = type_sym.AsBound();

  // Only a type that has no destructor of its own is destroyed part by part - its elements when it is a tuple or an
  // array, its attributes otherwise. A struct's parts are reached through its lowered form, which has to be one.
  const auto is_indexable = IsTypeCompTimeIndexable(type, *sm->CurrentScope);
  const auto is_arr = is_indexable and IsTypeArray(type, *sm->CurrentScope);
  if (not is_indexable and not llvm::isa<llvm::StructType>(elem_ty)) { return; }

  // Each part is read where it was found ("TypePart::Where").
  const auto parts = GetAllParts(type, *sm->CurrentScope);
  const auto i32_ty = llvm::Type::getInt32Ty(*ctx->Context);

  // Reverse order: the last part built is the first one
  // destroyed, mirroring the order they were initialized in.
  for (auto i = parts.size(); i > 0uz; --i) {
    auto const &part = parts[i - 1uz];
    if (part.Ref.Symbol == &type_sym or part.Ref.Symbol == bare_sym) { continue; }
    if (not NeedsDrop(part.Ref, *sm, meta)) { continue; }

    // What was moved out of this part, and taken apart in it, as paths from it.
    const auto under_part = [&](Vec<Vec<spp::utils::InternedId>> const &paths) {
      auto out = Vec<Vec<spp::utils::InternedId>>();
      for (auto const &path : paths) {
        if (path.empty() or path.front() != part.Step->NameId()) { continue; }
        out.emplace_back(path.begin() + 1, path.end());
      }
      return out;
    };
    const auto part_moved = under_part(moved);

    // An array is one value repeated, so its elements are reached by indexing into it; a tuple's and a struct's
    // are separate fields, found through the layout's index map: the S++ layout re-orders a struct's fields to
    // minimise padding, and a tuple's leaves out its valueless ("Void") elements.
    const auto part_ptr = is_arr
      ? ctx->Builder.CreateInBoundsGEP(
        elem_ty, ptr,
        {llvm::ConstantInt::get(i32_ty, 0), llvm::ConstantInt::get(i32_ty, static_cast<std::uint32_t>(part.Index))},
        "drop.elem" + uid + "." + part.Step->Val)
      : ctx->Builder.CreateStructGEP(
        elem_ty, ptr, GetPhysicalFieldIndex(*type_sym.LlvmInfo, part.Index), "drop.field" + uid + "." + part.Step->Val);
    EmitDrop(part.Ref, part_ptr, sm, meta, ctx, part_moved, under_part(taken_apart));
  }
}

namespace spp::codegen {
  /// The symbol "value" names in "scope": of the scope's owners (never a view of one), the one of its name declared
  /// where it was, as two of one name can be owned there; else whatever holds the name, for a value nothing declares.
  static auto FindOwned(
    analyse::scopes::Scope const &scope,
    analyse::utils::drop_utils::OwnedValue const &value) -> analyse::scopes::VariableSymbol*;
}

auto spp::codegen::FindOwned(
  analyse::scopes::Scope const &scope,
  analyse::utils::drop_utils::OwnedValue const &value) -> analyse::scopes::VariableSymbol* {
  if (not value.DeclaredAt.has_value()) { return scope.FindVarSymbol(value.Name.get(), true); }
  // A view ("FlowNarrowing": a flow-typed name, an "is" binding) owns nothing, though it can carry the name and the
  // position of the value it views: it is never what is dropped.
  for (auto *const sym : scope.GetOwners()) {
    if (sym->Kind == analyse::scopes::VariableKind::FlowNarrowing) { continue; }
    if (sym->Name->NameId() == value.Name->NameId() and sym->Name->PosStart() == *value.DeclaredAt) { return sym; }
  }
  return nullptr;
}

auto spp::codegen::EmitDynDropThunks(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void {
  // Each helper's body, in a function of its own: the builder's place and debug
  // location are put back after, and a helper has no debug scope, so none of
  // the caller's location may leak into it. Destroying one value may declare
  // another helper (a vtable built inside a destructor), so this runs until
  // none is left.
  const auto saved_block = ctx->Builder.GetInsertBlock();
  const auto saved_point = ctx->Builder.GetInsertPoint();
  const auto saved_loc = ctx->Builder.getCurrentDebugLocation();
  while (not ctx->DynDropThunks.empty()) {
    const auto [id, fn] = ctx->DynDropThunks.back();
    ctx->DynDropThunks.pop_back();
    if (not fn->empty()) { continue; }
    ctx->Builder.SetInsertPoint(llvm::BasicBlock::Create(*ctx->Context, "entry", fn));
    ctx->Builder.SetCurrentDebugLocation(llvm::DebugLoc());
    EmitDrop(TypeRef::Of(id, *sm->CurrentScope), fn->getArg(0), sm, meta, ctx);
    ctx->Builder.CreateRetVoid();
  }
  if (saved_block != nullptr) { ctx->Builder.SetInsertPoint(saved_block, saved_point); }
  ctx->Builder.SetCurrentDebugLocation(saved_loc);
}

auto spp::codegen::EmitScopeExit(
  analyse::scopes::Scope const *const into,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx,
  analyse::utils::drop_utils::OwnedScopes const &owned)
  -> void {
  // An early exit skips the ends of the scopes it jumps out of, so what they own is dropped at the jump instead,
  // innermost first, the order they would have been left in had control reached their ends.
  auto i = 0uz;
  for (auto const *scope = sm->CurrentScope; scope != nullptr and scope != into and i < owned.size(); scope = scope->Parent, ++i) {
    EmitOwnedDrops(*scope, owned[i], scope->AstNode, sm, meta, ctx);
  }
}

auto spp::codegen::EmitOwnedDrops(
  analyse::scopes::Scope const &scope,
  Vec<analyse::utils::drop_utils::OwnedValue> const &owned,
  asts::Ast const *const at,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx)
  -> void {
  // A path that already branched or returned dropped what it held where it left.
  const auto block = ctx->Builder.GetInsertBlock();
  if (owned.empty() or block == nullptr or block->hasTerminator()) { return; }
  for (auto const &value : owned) {
    const auto sym = FindOwned(scope, value);
    if (sym == nullptr or sym->LlvmInfo->Alloca == nullptr) {
      if (at == nullptr) { spp::Ice("a value owned where its lifetime ends has no storage to drop"); }
      Ice(*at, *sm->CurrentScope, "a value owned where its lifetime ends has no storage to drop");
    }
    EmitDrop(sym->TypeRefIn(scope), sym->LlvmInfo->Alloca, sm, meta, ctx, value.Moved, value.TakenApart);
  }
}

auto spp::codegen::EmitSuspendDestroy(
  Vec<Vec<analyse::utils::drop_utils::OwnedValue>> const &owned,
  asts::Ast const &at,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx)
  -> void {
  // The temporaries the statement suspended in holds go first, then each scope out to the coroutine's drops what it
  // still owns, newest first, before the next one out is left. A value partly moved out loses only what is left of it.
  EmitTemporaryDrops(meta->TemporaryBase, sm, meta, ctx);
  auto const *scope = sm->CurrentScope;
  for (auto const &scope_owned : owned) {
    if (scope == nullptr) { break; }
    EmitOwnedDrops(*scope, scope_owned, &at, sm, meta, ctx);
    scope = scope == meta->EnclosingFnScope ? nullptr : scope->Parent;
  }
  ctx->Builder.CreateBr(meta->LlvmGenerator->CleanupBlock);
}

auto spp::codegen::EmitOuterDrops(
  Vec<analyse::utils::drop_utils::OwnedValue> const &owned,
  asts::Ast const &at,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx)
  -> void {
  const auto block = ctx->Builder.GetInsertBlock();
  if (owned.empty() or block == nullptr or block->hasTerminator()) { return; }
  for (auto const &value : owned) {
    auto *sym = static_cast<analyse::scopes::VariableSymbol*>(nullptr);
    auto const *scope = sm->CurrentScope;
    while (scope != nullptr) {
      sym = FindOwned(*scope, value);
      if (sym != nullptr) { break; }
      scope = scope->Parent;
    }
    if (sym == nullptr or scope == nullptr or sym->LlvmInfo->Alloca == nullptr) {
      Ice(at, *sm->CurrentScope, "a value a join drops has no storage to drop");
    }
    EmitDrop(sym->TypeRefIn(*scope), sym->LlvmInfo->Alloca, sm, meta, ctx, value.Moved, value.TakenApart);
  }
}

auto spp::codegen::PushTemporary(
  llvm::Value *const ptr,
  analyse::scopes::TypeRef const &type,
  Vec<Vec<spp::utils::InternedId>> moved,
  LlvmCtx *const ctx)
  -> void {
  ctx->Pending->Held.push_back(
    {.Ptr = ptr, .Type = MakeShared<analyse::scopes::TypeRef>(type), .Moved = std::move(moved)});
}

auto spp::codegen::TemporaryDepth(
  LlvmCtx const *const ctx)
  -> std::size_t {
  return ctx->Pending->Held.size();
}

auto spp::codegen::EmitTemporaryDrops(
  const std::size_t from,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx)
  -> void {
  // Copied: dropping one can generate code that holds temporaries of its own.
  const auto held = ctx->Pending->Held;
  for (auto i = held.size(); i > from; --i) {
    const auto block = ctx->Builder.GetInsertBlock();
    if (block == nullptr or block->hasTerminator()) { return; }
    EmitDrop(*held[i - 1uz].Type, held[i - 1uz].Ptr, sm, meta, ctx, held[i - 1uz].Moved);
  }
}

auto spp::codegen::PopTemporaries(
  const std::size_t to,
  LlvmCtx *const ctx)
  -> void {
  if (ctx->Pending->Held.size() > to) { ctx->Pending->Held.resize(to); }
}

auto spp::codegen::EndTemporaryRegion(
  const std::size_t from,
  analyse::scopes::Scope const &scope,
  Vec<analyse::utils::drop_utils::OwnedValue> const &named,
  asts::Ast const *const at,
  analyse::scopes::ScopeManager *const sm,
  asts::meta::CompilerMetaData *const meta,
  LlvmCtx *const ctx)
  -> void {
  EmitTemporaryDrops(from, sm, meta, ctx);
  PopTemporaries(from, ctx);
  EmitOwnedDrops(scope, named, at, sm, meta, ctx);
}
