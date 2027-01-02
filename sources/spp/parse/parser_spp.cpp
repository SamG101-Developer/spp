module;
#include <spp/macros.hpp>
#include <spp/parse/macros.hpp>

#define NO_ANNOTATIONS Vec<Unique<AnnotationAst>>()

module spp.parse.parser_spp;
import spp.asts._all;
import spp.asts.generate.common_types;
import spp.asts.utils.ast_utils;
import spp.parse.errors.parser_error;
import spp.parse.errors.parser_error_builder;
import spp.utils.numbers;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, AnnotationAst);
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, AssignmentStatementAst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, AstClone);
use_alias(spp::asts, BinaryExpressionAst);
use_alias(spp::asts, BooleanLiteralAst);
use_alias(spp::asts, CaseExpressionAst);
use_alias(spp::asts, CaseExpressionBranchAst);
use_alias(spp::asts, CasePatternVariantAst);
use_alias(spp::asts, CasePatternVariantDestructureArrayAst);
use_alias(spp::asts, CasePatternVariantDestructureAttributeBindingAst);
use_alias(spp::asts, CasePatternVariantDestructureObjectAst);
use_alias(spp::asts, CasePatternVariantDestructureSkipMultipleArgumentsAst);
use_alias(spp::asts, CasePatternVariantDestructureSkipSingleArgumentAst);
use_alias(spp::asts, CasePatternVariantDestructureTupleAst);
use_alias(spp::asts, CasePatternVariantElseAst);
use_alias(spp::asts, CasePatternVariantElseCaseAst);
use_alias(spp::asts, CasePatternVariantExpressionAst);
use_alias(spp::asts, CasePatternVariantLiteralAst);
use_alias(spp::asts, CasePatternVariantSingleIdentifierAst);
use_alias(spp::asts, CharLiteralAst);
use_alias(spp::asts, ClassAttributeAst);
use_alias(spp::asts, ClassImplementationAst);
use_alias(spp::asts, ClassMemberAst);
use_alias(spp::asts, ClassPrototypeAst);
use_alias(spp::asts, ClosureExpressionAst);
use_alias(spp::asts, ClosureExpressionCaptureAst);
use_alias(spp::asts, ClosureExpressionCaptureGroupAst);
use_alias(spp::asts, ClosureExpressionParameterAndCaptureGroupAst);
use_alias(spp::asts, CmpStatementAst);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionMutAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, CoroutinePrototypeAst);
use_alias(spp::asts, ExitRun);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FloatLiteralAst);
use_alias(spp::asts, FoldExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionCallArgumentKeywordAst);
use_alias(spp::asts, FunctionCallArgumentPositionalAst);
use_alias(spp::asts, FunctionImplementationAst);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterGroupAst);
use_alias(spp::asts, FunctionParameterOptionalAst);
use_alias(spp::asts, FunctionParameterRequiredAst);
use_alias(spp::asts, FunctionParameterSelfAst);
use_alias(spp::asts, FunctionParameterVariadicAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, GenExpressionAst);
use_alias(spp::asts, GenWithExpressionAst);
use_alias(spp::asts, GenericArgumentAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, GenericParameterTypeConstraintsAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, InnerScopeAst);
use_alias(spp::asts, InnerScopeExpressionAst);
use_alias(spp::asts, IntegerLiteralAst);
use_alias(spp::asts, IsExpressionAst);
use_alias(spp::asts, LetStatementAst);
use_alias(spp::asts, LetStatementInitializedAst);
use_alias(spp::asts, LetStatementUninitializedAst);
use_alias(spp::asts, LiteralAst);
use_alias(spp::asts, LocalVariableAst);
use_alias(spp::asts, LocalVariableDestructureArrayAst);
use_alias(spp::asts, LocalVariableDestructureAttributeBindingAst);
use_alias(spp::asts, LocalVariableDestructureObjectAst);
use_alias(spp::asts, LocalVariableDestructureSkipMultipleArgumentsAst);
use_alias(spp::asts, LocalVariableDestructureSkipSingleArgumentAst);
use_alias(spp::asts, LocalVariableDestructureTupleAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAliasAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts, LogicalExpressionAst);
use_alias(spp::asts, LoopConditionalExpressionAst);
use_alias(spp::asts, LoopControlFlowStatementAst);
use_alias(spp::asts, LoopElseStatementAst);
use_alias(spp::asts, LoopExpressionAst);
use_alias(spp::asts, LoopIterableExpressionAst);
use_alias(spp::asts, ModuleImplementationAst);
use_alias(spp::asts, ModuleMemberAst);
use_alias(spp::asts, ModulePrototypeAst);
use_alias(spp::asts, ObjectInitializerArgumentAst);
use_alias(spp::asts, ObjectInitializerArgumentGroupAst);
use_alias(spp::asts, ObjectInitializerArgumentKeywordAst);
use_alias(spp::asts, ObjectInitializerArgumentShorthandAst);
use_alias(spp::asts, ObjectInitializerAst);
use_alias(spp::asts, ParenthesisedExpressionAst);
use_alias(spp::asts, PatternGuardAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorAst);
use_alias(spp::asts, PostfixExpressionOperatorDerefAst);
use_alias(spp::asts, PostfixExpressionOperatorEarlyReturnAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorIndexAst);
use_alias(spp::asts, PostfixExpressionOperatorKeywordAwaitAst);
use_alias(spp::asts, PostfixExpressionOperatorKeywordNotAst);
use_alias(spp::asts, PostfixExpressionOperatorKeywordResAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, PostfixExpressionOperatorSliceAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, PrimaryExpressionAst);
use_alias(spp::asts, RetStatementAst);
use_alias(spp::asts, SpreadExpressionAst);
use_alias(spp::asts, StatementAst);
use_alias(spp::asts, StringLiteralAst);
use_alias(spp::asts, SubroutinePrototypeAst);
use_alias(spp::asts, SupImplementationAst);
use_alias(spp::asts, SupMemberAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, SupPrototypeFunctionsAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts, TypePostfixExpressionAst);
use_alias(spp::asts, TypePostfixExpressionOperatorAst);
use_alias(spp::asts, TypePostfixExpressionOperatorNestedTypeAst);
use_alias(spp::asts, TypeStatementAst);
use_alias(spp::asts, TypeUnaryExpressionAst);
use_alias(spp::asts, TypeUnaryExpressionOperatorAst);
use_alias(spp::asts, TypeUnaryExpressionOperatorBorrowAst);
use_alias(spp::asts, TypeUnaryExpressionOperatorNamespaceAst);
use_alias(spp::asts, UnaryExpressionAst);
use_alias(spp::asts, UnaryExpressionOperatorAst);
use_alias(spp::asts, UnaryExpressionOperatorAsyncAst);
use_alias(spp::asts, UnaryExpressionOperatorBitNotAst);
use_alias(spp::asts, UseStatementAst);
use_alias(spp::asts, UseStatementVariableAst);

namespace spp::parse {
  using enum lex::SppTokenType;

  static constexpr auto kBinChars = StrView("01");
  static constexpr auto kOctChars = StrView("01234567");
  static constexpr auto kDecChars = StrView("0123456789");
  static constexpr auto kHexChars = StrView("0123456789abcdef");

  /// How tightly the binary operator "kind" binds, from 1; 0 for a token that is
  /// not one.
  static auto BinaryPrecedence(lex::SppTokenType kind) -> std::uint8_t;
}

auto spp::parse::BinaryPrecedence(const lex::SppTokenType kind) -> std::uint8_t {
  switch (kind) {
    case TK_ADD_ASSIGN:
    case TK_SUB_ASSIGN:
    case TK_MUL_ASSIGN:
    case TK_DIV_ASSIGN:
    case TK_REM_ASSIGN:
    case TK_POW_ASSIGN:
    case TK_BIT_IOR_ASSIGN:
    case TK_BIT_XOR_ASSIGN:
    case TK_BIT_AND_ASSIGN:
    case TK_BIT_SHL_ASSIGN:
    case TK_BIT_SHR_ASSIGN: return 1;
    case KW_OR: return 2;
    case KW_AND: return 3;
    case KW_IS: return 4;
    case TK_EQ:
    case TK_NE:
    case TK_LT:
    case TK_LE:
    case TK_GT:
    case TK_GE: return 5;
    case TK_BIT_IOR: return 6;
    case TK_BIT_XOR: return 7;
    case TK_BIT_AND: return 8;
    case TK_BIT_SHL:
    case TK_BIT_SHR: return 9;
    case TK_ADD:
    case TK_SUB: return 10;
    case TK_MUL:
    case TK_DIV:
    case TK_REM:
    case TK_POW: return 11;
    default: return 0;
  }
}

SPP_MOD_BEGIN

auto spp::parse::ParserSpp::Parse() -> Unique<ModulePrototypeAst> {
  auto root = ParseRoot();
  if (root == nullptr) {
    auto const &token = _Tokens[*_ErrorBuilder->Pos];
    _ErrorBuilder->Offset = token.Offset;
    _ErrorBuilder->Length = token.Length;
    _ErrorBuilder->Raise();
  }
  return root;
}

auto spp::parse::ParserSpp::ParseRoot() -> Unique<ModulePrototypeAst> {
  PARSE_ONCE(p1, ParseModulePrototype)
  PARSE_ONCE(_a, ParseEof);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseEof() -> lex::Token {
  return _TakeTok(SP_EOF, SP_EOF);
}

auto spp::parse::ParserSpp::ParseModulePrototype()
  -> Unique<ModulePrototypeAst> {
  PARSE_ONCE(p1, ParseModuleImplementation);
  return _CreateAst<ModulePrototypeAst>(p1);
}

auto spp::parse::ParserSpp::ParseModuleImplementation()
  -> Unique<ModuleImplementationAst> {
  PARSE_ZERO_OR_MORE(p1, ParseModuleMember, ParseNewline);
  return _CreateAst<ModuleImplementationAst>(p1);
}

auto spp::parse::ParserSpp::ParseModuleMember()
  -> Unique<Ast> {
  // The annotations are parsed once, for whichever member they turn out to annotate.
  PARSE_ZERO_OR_MORE(p0, ParseAnnotation);
  PARSE_ALTERNATE(
    p1, Ast,
    [&] { return _ParseFunctionPrototype(p0); },
    [&] { return _ParseClassPrototype(p0); },
    [&] { return _ParseSupPrototypeExtension(p0); },
    [&] { return _ParseSupPrototypeFunctions(p0); },
    [&] { return _WithAnnotations(p0, ParseUseStatement()); },
    [&] { return _WithAnnotations(p0, ParseUseVarStatement()); },
    [&] { return _WithAnnotations(p0, ParseTypeStatement()); },
    [&] { return _WithAnnotations(p0, ParseCmpStatement()); });
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::_ParseClassPrototype(Annotations &p1)
  -> Unique<ClassPrototypeAst> {
  PARSE_ONCE(p2, _ParseTok<KW_CLS>);
  PARSE_ONCE(p3, ParseUpperIdentifier);
  PARSE_OPTIONAL(p4, ParseGenericParameterGroup);
  PARSE_ONCE(p5, ParseClassImplementation);
  return _CreateAst<ClassPrototypeAst>(
    p1, p2, TypeIdentifierAst::FromIdentifier(*p3), p4, p5);
}

auto spp::parse::ParserSpp::ParseClassImplementation()
  -> Unique<ClassImplementationAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_CURLY_BRACE>);
  PARSE_ZERO_OR_MORE(p2, ParseClassMember, ParseNewline);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_CURLY_BRACE>);
  return _CreateAst<ClassImplementationAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseClassMember()
  -> Unique<Ast> {
  PARSE_ALTERNATE(p1, Ast, ParseClassAttribute);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseClassAttribute()
  -> Unique<ClassAttributeAst> {
  PARSE_ZERO_OR_MORE(p1, ParseAnnotation);
  PARSE_ONCE(p2, ParseIdentifier);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  PARSE_OPTIONAL(p5, ParseClassAttributeDefaultValue);
  return _CreateAst<ClassAttributeAst>(p1, p2, p4, p5);
}

auto spp::parse::ParserSpp::ParseClassAttributeDefaultValue()
  -> Unique<ExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p2, ParseExpression);
  return FORWARD_AST(p2);
}

auto spp::parse::ParserSpp::_ParseSupPrototypeFunctions(Annotations &p0)
  -> Unique<SupPrototypeFunctionsAst> {
  PARSE_ONCE(p1, _ParseTok<KW_SUP>);
  PARSE_OPTIONAL(p2, ParseGenericParameterGroup);
  PARSE_ONCE(p3, ParseTypeExpression);
  PARSE_ONCE(p4, ParseSupImplementation);
  return _CreateAst<SupPrototypeFunctionsAst>(p0, p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::_ParseSupPrototypeExtension(Annotations &p0)
  -> Unique<SupPrototypeExtensionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_SUP>);
  PARSE_OPTIONAL(p2, ParseGenericParameterGroup);
  PARSE_ONCE(p3, ParseTypeExpression);
  PARSE_ONCE(p4, _ParseTok<KW_EXT>);
  PARSE_ONCE(p5, ParseTypeExpression);
  PARSE_ONCE(p6, ParseSupImplementation);
  return _CreateAst<SupPrototypeExtensionAst>(p0, p1, p2, p3, p5, p6);
}

auto spp::parse::ParserSpp::ParseSupImplementation()
  -> Unique<SupImplementationAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_CURLY_BRACE>);
  PARSE_ZERO_OR_MORE(p2, ParseSupMember, ParseNewline);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_CURLY_BRACE>);
  return _CreateAst<SupImplementationAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseSupMember()
  -> Unique<Ast> {
  // As a module member's: the annotations once, for whichever member they annotate.
  PARSE_ZERO_OR_MORE(p0, ParseAnnotation);
  PARSE_ALTERNATE(
    p1, Ast,
    [&] { return _ParseFunctionPrototype(p0); },
    [&] { return _WithAnnotations(p0, ParseTypeStatement()); },
    [&] { return _WithAnnotations(p0, ParseCmpStatement()); });
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::_ParseFunctionPrototype(Annotations &annotations)
  -> Unique<FunctionPrototypeAst> {
  PARSE_ALTERNATE(
    p1, FunctionPrototypeAst,
    [&] { return _ParseSubroutinePrototype(annotations); },
    [&] { return _ParseCoroutinePrototype(annotations); });
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::_ParseSubroutinePrototype(Annotations &p1)
  -> Unique<SubroutinePrototypeAst> {
  PARSE_OPTIONAL(p2, _ParseTok<KW_CMP>);
  PARSE_ONCE(p3, _ParseTok<KW_FUN>);
  PARSE_ONCE(p4, ParseIdentifier);
  PARSE_OPTIONAL(p5, ParseGenericParameterGroup);
  PARSE_ONCE(p6, ParseFunctionParameterGroup);
  PARSE_ONCE(p7, _ParseTok<TK_ARROW_RIGHT>);
  PARSE_ONCE(p8, ParseTypeExpression);
  PARSE_ONCE(p9, ParseFunctionImplementation);
  return _CreateAst<SubroutinePrototypeAst>(
    p1, p2, p3, p4, p5, p6, p8, p9);
}

auto spp::parse::ParserSpp::_ParseCoroutinePrototype(Annotations &p1)
  -> Unique<CoroutinePrototypeAst> {
  PARSE_ONCE(p2, _ParseTok<KW_COR>);
  PARSE_ONCE(p3, ParseIdentifier);
  PARSE_OPTIONAL(p4, ParseGenericParameterGroup);
  PARSE_ONCE(p5, ParseFunctionParameterGroup);
  PARSE_ONCE(p6, _ParseTok<TK_ARROW_RIGHT>);
  PARSE_ONCE(p7, ParseTypeExpression);
  PARSE_ONCE(p8, ParseFunctionImplementation);
  return _CreateAst<CoroutinePrototypeAst>(
    p1, nullptr, p2, p3, p4, p5, p7, p8);
}

auto spp::parse::ParserSpp::ParseFunctionImplementation()
  -> Unique<FunctionImplementationAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_CURLY_BRACE>);
  PARSE_ZERO_OR_MORE(p2, ParseFunctionMember, ParseNewline);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_CURLY_BRACE>);
  return _CreateAst<FunctionImplementationAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseFunctionMember()
  -> Unique<StatementAst> {
  PARSE_ONCE(p1, ParseStatement);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseFunctionParameterGroup()
  -> Unique<FunctionParameterGroupAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(p2, ParseFunctionParameter, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<FunctionParameterGroupAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseFunctionParameter()
  -> Unique<FunctionParameterAst> {
  PARSE_ALTERNATE(
    p1, FunctionParameterAst, ParseFunctionParameterVariadic,
    ParseFunctionParameterOptional, ParseFunctionParameterRequired,
    ParseFunctionParameterSelf);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseFunctionParameterSelf()
  -> Unique<FunctionParameterSelfAst> {
  PARSE_ALTERNATE(
    p1, FunctionParameterSelfAst,
    ParseFunctionParameterSelfWithoutConvention,
    ParseFunctionParameterSelfWithConvention);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseFunctionParameterSelfWithConvention()
  -> Unique<FunctionParameterSelfAst> {
  PARSE_ONCE(p1, ParseConvention);
  PARSE_ONCE(p2, ParseSelfIdentifier);
  return _CreateAst<FunctionParameterSelfAst>(
    p1, _CreateAst<LocalVariableSingleIdentifierAst>(
      nullptr, p2, nullptr));
}

auto spp::parse::ParserSpp::ParseFunctionParameterSelfWithoutConvention()
  -> Unique<FunctionParameterSelfAst> {
  PARSE_OPTIONAL(p1, _ParseTok<KW_MUT>)
  PARSE_ONCE(p2, ParseSelfIdentifier);
  return _CreateAst<FunctionParameterSelfAst>(
    nullptr, _CreateAst<LocalVariableSingleIdentifierAst>(
      p1, p2, nullptr));
}

auto spp::parse::ParserSpp::ParseFunctionParameterRequired()
  -> Unique<FunctionParameterRequiredAst> {
  PARSE_ONCE(p1, ParseLocalVariable);
  PARSE_ONCE(p2, _ParseTok<TK_COLON>);
  PARSE_ONCE(p3, ParseTypeExpression);
  return _CreateAst<FunctionParameterRequiredAst>(p1, p3);
}

auto spp::parse::ParserSpp::ParseFunctionParameterOptional()
  -> Unique<FunctionParameterOptionalAst> {
  PARSE_ONCE(p1, ParseLocalVariable);
  PARSE_ONCE(p2, _ParseTok<TK_COLON>);
  PARSE_ONCE(p3, ParseTypeExpression);
  PARSE_ONCE(p4, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p5, ParseExpression);
  return _CreateAst<FunctionParameterOptionalAst>(p1, p3, p5);
}

auto spp::parse::ParserSpp::ParseFunctionParameterVariadic()
  -> Unique<FunctionParameterVariadicAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_ONCE(p2, ParseLocalVariable);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  p4->LastTypePart()->MarkPackPosition();
  return _CreateAst<FunctionParameterVariadicAst>(p1, p2, p4);
}

auto spp::parse::ParserSpp::ParseFunctionCallArgumentGroup()
  -> Unique<FunctionCallArgumentGroupAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(p2, ParseFunctionCallArgument, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<FunctionCallArgumentGroupAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseFunctionCallArgument()
  -> Unique<FunctionCallArgumentAst> {
  PARSE_ALTERNATE(
    p1, FunctionCallArgumentAst, ParseFunctionCallArgumentKeyword,
    ParseFunctionCallArgumentPositional);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseFunctionCallArgumentPositional()
  -> Unique<FunctionCallArgumentPositionalAst> {
  PARSE_OPTIONAL(p1, ParseConvention);
  PARSE_OPTIONAL(p2, _ParseTok<TK_DOUBLE_DOT>)
  PARSE_ONCE(p3, ParseExpression);
  return _CreateAst<FunctionCallArgumentPositionalAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseFunctionCallArgumentKeyword()
  -> Unique<FunctionCallArgumentKeywordAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(p2, _ParseTok<TK_ASSIGN>);
  PARSE_OPTIONAL(p3, ParseConvention);
  PARSE_ONCE(p4, ParseExpression);
  return _CreateAst<FunctionCallArgumentKeywordAst>(p1, p3, p4);
}

auto spp::parse::ParserSpp::ParseGenericParameterGroup()
  -> Unique<GenericParameterGroupAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ONE_OR_MORE(p2, ParseGenericParameter, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<GenericParameterGroupAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseGenericParameter()
  -> Unique<GenericParameterAst> {
  PARSE_ALTERNATE(
    p1, GenericParameterAst, ParseGenericParameterType,
    ParseGenericParameterComp);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericParameterComp()
  -> Unique<GenericParameterAst> {
  PARSE_ALTERNATE(
    p1, GenericParameterAst, ParseGenericParameterCompVariadic,
    ParseGenericParameterCompOptional, ParseGenericParameterCompRequired);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericParameterCompRequired()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CMP>);
  PARSE_ONCE(p2, ParseIdentifier);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  PARSE_OPTIONAL(p5, _ParseTok<KW_AND>);
  auto p6 = p5 != nullptr ? ParseExpression() : nullptr;
  if (p5 != nullptr and p6 == nullptr) { return nullptr; }
  return _CreateAst<GenericParameterAst>(
    p1, nullptr, TypeIdentifierAst::FromIdentifier(*p2), nullptr, p4, p6, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseGenericParameterCompOptional()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CMP>);
  PARSE_ONCE(p2, ParseIdentifier);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  PARSE_OPTIONAL(p5, _ParseTok<KW_AND>);
  auto p6 = p5 != nullptr ? ParseExpression() : nullptr;
  if (p5 != nullptr and p6 == nullptr) { return nullptr; }
  PARSE_ONCE(p7, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p8, ParseExpression);
  return _CreateAst<GenericParameterAst>(
    p1, nullptr, TypeIdentifierAst::FromIdentifier(*p2), nullptr, p4, p6, nullptr, p8);
}

auto spp::parse::ParserSpp::ParseGenericParameterCompVariadic()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CMP>);
  PARSE_ONCE(p2, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_ONCE(p3, ParseIdentifier);
  PARSE_ONCE(p4, _ParseTok<TK_COLON>);
  PARSE_ONCE(p5, ParseTypeExpression);
  PARSE_OPTIONAL(p6, _ParseTok<KW_AND>);
  auto p7 = p6 != nullptr ? ParseExpression() : nullptr;
  if (p6 != nullptr and p7 == nullptr) { return nullptr; }
  return _CreateAst<GenericParameterAst>(
    p1, p2, TypeIdentifierAst::FromIdentifier(*p3), nullptr, p5, p7, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseGenericParameterType()
  -> Unique<GenericParameterAst> {
  PARSE_ALTERNATE(
    p1, GenericParameterAst, ParseGenericParameterTypeVariadic,
    ParseGenericParameterTypeOptional, ParseGenericParameterTypeRequired);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericParameterTypeRequired()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, ParseTypeIdentifier);
  PARSE_OPTIONAL(p2, ParseGenericParameterTypeConstraints);
  return _CreateAst<GenericParameterAst>(
    nullptr, nullptr, p1, p2, nullptr, nullptr, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseGenericParameterTypeOptional()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, ParseTypeIdentifier);
  PARSE_OPTIONAL(p2, ParseGenericParameterTypeConstraints);
  PARSE_ONCE(p3, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p4, ParseTypeExpression);
  return _CreateAst<GenericParameterAst>(
    nullptr, nullptr, p1, p2, nullptr, nullptr, p4, nullptr);
}

auto spp::parse::ParserSpp::ParseGenericParameterTypeVariadic()
  -> Unique<GenericParameterAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_ONCE(p2, ParseTypeIdentifier);
  PARSE_OPTIONAL(p3, ParseGenericParameterTypeConstraints);
  p2->MarkPackPosition();
  return _CreateAst<GenericParameterAst>(
    nullptr, p1, p2, p3, nullptr, nullptr, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseGenericParameterTypeConstraints()
  -> Unique<GenericParameterTypeConstraintsAst> {
  PARSE_ONCE(p1, _ParseTok<TK_COLON>);
  PARSE_ONE_OR_MORE(p2, ParseTypeExpression, _ParseTok<KW_AND>);
  return _CreateAst<GenericParameterTypeConstraintsAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseGenericArgumentGroup()
  -> Unique<GenericArgumentGroupAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ONE_OR_MORE(p2, ParseGenericArgument, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<GenericArgumentGroupAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseGenericArgument()
  -> Unique<GenericArgumentAst> {
  PARSE_ALTERNATE(
    p1, GenericArgumentAst, ParseGenericArgumentType,
    ParseGenericArgumentComp);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericArgumentComp()
  -> Unique<GenericArgumentAst> {
  PARSE_ALTERNATE(
    p1, GenericArgumentAst, ParseGenericArgumentCompKeyword,
    ParseGenericArgumentCompPositional);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericArgumentCompPositional()
  -> Unique<GenericArgumentAst> {
  PARSE_ONCE(p1, ParseExpression);
  return GenericArgumentAst::NewComp(nullptr, std::move(p1));
}

auto spp::parse::ParserSpp::ParseGenericArgumentCompKeyword()
  -> Unique<GenericArgumentAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(_a, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p2, ParseExpression);
  return _CreateAst<GenericArgumentAst>(
    TypeIdentifierAst::FromIdentifier(*p1), nullptr, p2);
}

auto spp::parse::ParserSpp::ParseGenericArgumentType()
  -> Unique<GenericArgumentAst> {
  PARSE_ALTERNATE(
    p1, GenericArgumentAst, ParseGenericArgumentTypeKeyword,
    ParseGenericArgumentTypePositional);
  PARSE_NEGATE(TK_LEFT_PARENTHESIS)
  PARSE_NEGATE(TK_COLON)
  PARSE_NEGATE(TK_DOUBLE_COLON)
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenericArgumentTypePositional()
  -> Unique<GenericArgumentAst> {
  // 1964
  PARSE_ONCE(p1, ParseTypeExpression);
  p1->LastTypePart()->MarkPackPosition();
  return GenericArgumentAst::NewType(nullptr, AstClone(p1));
}

auto spp::parse::ParserSpp::ParseGenericArgumentTypeKeyword()
  -> Unique<GenericArgumentAst> {
  PARSE_ONCE(p1, ParseUpperIdentifier);
  PARSE_ONCE(_a, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p2, ParseTypeExpression);
  p2->LastTypePart()->MarkPackPosition();
  return _CreateAst<GenericArgumentAst>(
    TypeIdentifierAst::FromIdentifier(*p1), p2, nullptr);
}

auto spp::parse::ParserSpp::ParseAnnotation()
  -> Unique<AnnotationAst> {
  PARSE_ALTERNATE(p1, AnnotationAst, ParseAnnotationCall,
  ParseAnnotationNoCall);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseAnnotationCall()
  -> Unique<AnnotationAst> {
  PARSE_ONCE(p1, _ParseTok<TK_EXCLAMATION_MARK>);
  PARSE_ONCE(p2, ParsePostfixExpressionStrictlyStaticAccessZero)
  PARSE_OPTIONAL(p3, ParseGenericArgumentGroup);
  PARSE_ONCE(p4, ParseFunctionCallArgumentGroup);
  return _CreateAst<AnnotationAst>(p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParseAnnotationNoCall()
  -> Unique<AnnotationAst> {
  PARSE_ONCE(p1, _ParseTok<TK_EXCLAMATION_MARK>);
  PARSE_ONCE(p2, ParsePostfixExpressionStrictlyStaticAccessZero);
  return _CreateAst<AnnotationAst>(p1, p2, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseExpression()
  -> Unique<ExpressionAst> {
  return _Memoised(_ExpressionMemo, [this] { return ParseBinaryExpression(); });
}

auto spp::parse::ParserSpp::ParseBinaryExpression(const std::uint8_t min_prec)
  -> Unique<ExpressionAst> {
  PARSE_ONCE(lhs, ParseUnaryExpression);

  while (true) {
    const auto saved = _Pos;
    const auto kind = _Tokens[_Pos].Type;
    const auto prec = BinaryPrecedence(kind);
    if (prec == 0 or prec < min_prec) { break; }

    // A "|" starting a line opens a closure, so never continues the line before.
    const auto is_bar = kind == TK_BIT_IOR or kind == TK_BIT_IOR_ASSIGN;
    if (is_bar and _LineFeedAhead()) { break; }
    const auto op = _TakeTok(kind, kind);

    if (kind == KW_IS) {
      PARSE_ONCE(rhs, ParseCaseExpressionPatternVariantDestructure);
      lhs = _CreateAst<IsExpressionAst>(lhs, op, rhs);
      continue;
    }

    auto rhs = ParseBinaryExpression(static_cast<std::uint8_t>(prec + 1));
    if (rhs == nullptr) {
      _Pos = saved;
      break;
    }
    if (LogicalExpressionAst::IsLogicalOperator(kind)) { lhs = _CreateAst<LogicalExpressionAst>(lhs, op, rhs); }
    else { lhs = _CreateAst<BinaryExpressionAst>(lhs, op, rhs); }
  }

  return lhs;
}

auto spp::parse::ParserSpp::ParseUnaryExpression()
  -> Unique<ExpressionAst> {
  PARSE_ZERO_OR_MORE(p1, ParseUnaryExpressionOp);
  PARSE_ONCE(p2, ParsePostfixExpression);
  return genex::fold_left(
    p1 | genex::views::move_reverse, std::move(p2),
    [](Unique<ExpressionAst> &&acc, Unique<UnaryExpressionOperatorAst> &&x) {
      return _CreateAst<UnaryExpressionAst>(std::move(x), std::move(acc));
    });
}

auto spp::parse::ParserSpp::ParseUnaryExpressionOp()
  -> Unique<UnaryExpressionOperatorAst> {
  PARSE_ALTERNATE(
    p1, UnaryExpressionOperatorAst, ParseUnaryExpressionOpAsync, ParseUnaryExpressionOpBitNot);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseUnaryExpressionOpAsync()
  -> Unique<UnaryExpressionOperatorAsyncAst> {
  PARSE_ONCE(p1, _ParseTok<KW_ASYNC>);
  return _CreateAst<UnaryExpressionOperatorAsyncAst>(p1);
}

auto spp::parse::ParserSpp::ParseUnaryExpressionOpBitNot()
  -> Unique<UnaryExpressionOperatorBitNotAst> {
  PARSE_ONCE(p1, _ParseTok<TK_BIT_NOT>);
  return _CreateAst<UnaryExpressionOperatorBitNotAst>(p1);
}

auto spp::parse::ParserSpp::ParsePostfixExpression()
  -> Unique<ExpressionAst> {
  PARSE_ONCE(p1, ParsePrimaryExpression);
  PARSE_ZERO_OR_MORE(p2, ParsePostfixExpressionOp);
  return genex::fold_left(
    p2 | genex::views::move, std::move(p1),
    [](Unique<ExpressionAst> &&acc, Unique<PostfixExpressionOperatorAst> &&x) {
      return _CreateAst<PostfixExpressionAst>(std::move(acc), std::move(x));
    });
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOp()
  -> Unique<PostfixExpressionOperatorAst> {
  PARSE_ALTERNATE(
    p1, PostfixExpressionOperatorAst, ParsePostfixExpressionOpDeref,
    ParsePostfixExpressionOpEarlyReturn, ParsePostfixExpressionOpFunctionCall,
    ParsePostfixExpressionOpRuntimeMemberAccess,
    ParsePostfixExpressionOpStaticMemberAccess,
    ParsePostfixExpressionOpKeywordNot, ParsePostfixExpressionOpKeywordRes,
    ParsePostfixExpressionOpKeywordAwait, ParsePostfixExpressionOpSlice,
    ParsePostfixExpressionOpIndex);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpDeref()
  -> Unique<PostfixExpressionOperatorDerefAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DEREF>);
  PARSE_NEGATE(LX_IDENTIFIER)
  PARSE_NEGATE(LX_TYPE_IDENTIFIER)
  return _CreateAst<PostfixExpressionOperatorDerefAst>(p1);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpEarlyReturn()
  -> Unique<PostfixExpressionOperatorEarlyReturnAst> {
  PARSE_ONCE(p1, _ParseTok<TK_QUESTION_MARK>);
  return _CreateAst<PostfixExpressionOperatorEarlyReturnAst>(p1);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpFunctionCall()
  -> Unique<PostfixExpressionOperatorFunctionCallAst> {
  if (_LineFeedAhead()) { return nullptr; }
  PARSE_OPTIONAL(p1, ParseGenericArgumentGroup);
  PARSE_ONCE(p2, ParseFunctionCallArgumentGroup);
  PARSE_OPTIONAL(p3, ParseFoldExpression);
  return _CreateAst<PostfixExpressionOperatorFunctionCallAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpRuntimeMemberAccess()
  -> Unique<PostfixExpressionOperatorRuntimeMemberAccessAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOT>);
  PARSE_ALTERNATE(
    p2, IdentifierAst, ParseIdentifier, ParseNumericIdentifier);
  return _CreateAst<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    p1, p2);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpStaticMemberAccess()
  -> Unique<PostfixExpressionOperatorStaticMemberAccessAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_COLON>);
  PARSE_ONCE(p2, ParseIdentifier);
  return _CreateAst<PostfixExpressionOperatorStaticMemberAccessAst>(
    p1, p2);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpKeywordNot()
  -> Unique<PostfixExpressionOperatorKeywordNotAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOT>);
  PARSE_ONCE(p2, _ParseTok<KW_NOT>);
  return _CreateAst<PostfixExpressionOperatorKeywordNotAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpKeywordAwait()
  -> Unique<PostfixExpressionOperatorKeywordAwaitAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOT>);
  PARSE_ONCE(p2, _ParseTok<KW_AWAIT>);
  return _CreateAst<PostfixExpressionOperatorKeywordAwaitAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpKeywordRes()
  -> Unique<PostfixExpressionOperatorKeywordResAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOT>);
  PARSE_ONCE(p2, _ParseTok<KW_RES>);
  PARSE_ONCE(p3, ParseFunctionCallArgumentGroup)
  return _CreateAst<PostfixExpressionOperatorKeywordResAst>(p1, p3);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpIndex()
  -> Unique<PostfixExpressionOperatorIndexAst> {
  if (_LineFeedAhead()) { return nullptr; }
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_OPTIONAL(p2, _ParseTok<KW_MUT>);
  PARSE_ONCE(p3, ParseExpression);
  PARSE_ONCE(p4, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<PostfixExpressionOperatorIndexAst>(p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionOpSlice()
  -> Unique<PostfixExpressionOperatorSliceAst> {
  if (_LineFeedAhead()) { return nullptr; }
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_OPTIONAL(p2, _ParseTok<KW_MUT>);
  PARSE_OPTIONAL(p3, ParseExpression);
  PARSE_ONCE(p4, _ParseTok<KW_TO>);
  PARSE_OPTIONAL(p5, ParseExpression);
  PARSE_ONCE(p6, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<PostfixExpressionOperatorSliceAst>(
    p1, p2, p3, p5, p6);
}

auto spp::parse::ParserSpp::ParsePostfixExpressionStrictlyStaticAccessZero()
  -> Unique<ExpressionAst> {
  PARSE_ONCE(p1, ParseIdentifierAsExpression);
  PARSE_ZERO_OR_MORE(
    p2, ParsePostfixExpressionOpStaticMemberAccess);
  return genex::fold_left(
    p2 | genex::views::move, std::move(p1),
    [](Unique<ExpressionAst> &&acc, Unique<PostfixExpressionOperatorStaticMemberAccessAst> &&x) {
      return _CreateAst<PostfixExpressionAst>(std::move(acc), std::move(x));
    });
}

auto spp::parse::ParserSpp::ParsePostfixExpressionStrictlyStaticAccessOne()
  -> Unique<ExpressionAst> {
  PARSE_ONCE(p1, ParseIdentifierAsExpression);
  PARSE_ONE_OR_MORE(
    p2, ParsePostfixExpressionOpStaticMemberAccess);
  return genex::fold_left(
    p2 | genex::views::move, std::move(p1),
    [](Unique<ExpressionAst> &&acc, Unique<PostfixExpressionOperatorStaticMemberAccessAst> &&x) {
      return _CreateAst<PostfixExpressionAst>(
        std::move(acc), std::move(x));
    });
}

auto spp::parse::ParserSpp::ParsePrimaryExpression()
  -> Unique<ExpressionAst> {
  PARSE_ALTERNATE(
    p1, PrimaryExpressionAst, ParseClosureExpression,
    ParseParenthesisedExpression, ParseLiteral, ParseObjectInitializer,
    ParseCaseOfExpression, ParseCaseExpression, ParseLoopExpression,
    ParseGenExpression, ParseTypeExpression, ParseIdentifier,
    ParseSelfIdentifier, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); },
    ParseFoldExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseParenthesisedExpression()
  -> Unique<ParenthesisedExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ONCE(p2, ParseExpression);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<ParenthesisedExpressionAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseFoldExpression()
  -> Unique<FoldExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  return _CreateAst<FoldExpressionAst>(p1);
}

auto spp::parse::ParserSpp::ParseSpreadExpression()
  -> Unique<SpreadExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_ONCE(p2, ParseExpression);
  return _CreateAst<SpreadExpressionAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseCaseExpression()
  -> Unique<CaseExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CASE>);
  PARSE_ONCE(p2, ParseExpression);
  PARSE_ONCE(p3, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  PARSE_ZERO_OR_MORE(p4, ParseCaseExpressionBranch);
  return CaseExpressionAst::NewNonPatternMatch(
    p1, std::move(p2), std::move(p3), std::move(p4));
}

auto spp::parse::ParserSpp::ParseCaseExpressionBranch()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ALTERNATE(
    p1, CaseExpressionBranchAst, ParseCaseExpressionBranchElseCase,
    ParseCaseExpressionBranchElse)
  return p1;
}

auto spp::parse::ParserSpp::ParseCaseExpressionBranchElse()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ONCE(p1, ParseCaseExpressionPatternVariantElse);
  PARSE_ONCE(p2, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })

  auto temp = Vec<decltype(p1)>(1);
  temp[0] = std::move(p1);
  return _CreateAst<CaseExpressionBranchAst>(nullptr, std::move(temp), nullptr, p2);
}

auto spp::parse::ParserSpp::ParseCaseExpressionBranchElseCase()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ONCE(p1, ParseCaseExpressionPatternVariantElseCase);

  auto else_pattern = unique_cast<CasePatternVariantAst>(
    _CreateAst<CasePatternVariantElseAst>(nullptr));
  auto temp_1 = Vec<Unique<StatementAst>>();
  auto ptr = unique_cast<StatementAst>(
    std::move(unique_cast<CasePatternVariantElseCaseAst>(std::move(p1))->CaseExpr));
  temp_1.emplace_back(std::move(ptr));

  auto else_case_body = _CreateAst<InnerScopeExpressionAst>(nullptr, std::move(temp_1), nullptr);
  auto temp_2 = Vec<decltype(else_pattern)>();
  temp_2.emplace_back(std::move(else_pattern));
  return _CreateAst<CaseExpressionBranchAst>(nullptr, temp_2, nullptr, else_case_body);
}

auto spp::parse::ParserSpp::ParseCaseOfExpression()
  -> Unique<CaseExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CASE>);
  PARSE_ONCE(p2, ParseExpression);
  PARSE_ONCE(p3, _ParseTok<KW_OF>);
  PARSE_ONCE(p4, _ParseTok<TK_LEFT_CURLY_BRACE>);
  PARSE_ONE_OR_MORE(p5, ParseCaseOfExpressionBranch, ParseNewline);
  PARSE_ONCE(p6, _ParseTok<TK_RIGHT_CURLY_BRACE>);
  return _CreateAst<CaseExpressionAst>(p1, p2, p3, p5);
}

auto spp::parse::ParserSpp::ParseCaseOfExpressionBranch()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ALTERNATE(
    p1, CaseExpressionBranchAst, ParseCaseOfExpressionBranchDestructuring,
    ParseCaseOfExpressionBranchComparing, ParseCaseExpressionBranchElseCase,
    ParseCaseExpressionBranchElse);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseOfExpressionBranchDestructuring()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ONCE(p1, _ParseTok<KW_IS>);
  PARSE_ONCE(p2, ParseCaseExpressionPatternVariantDestructure);
  PARSE_OPTIONAL(p3, ParsePatternGuard)
  PARSE_ONCE(p4, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  auto temp = Vec<decltype(p2)>(1);
  temp[0] = std::move(p2);
  return _CreateAst<CaseExpressionBranchAst>(p1, temp, p3, p4);
}

auto spp::parse::ParserSpp::ParseCaseOfExpressionBranchComparing()
  -> Unique<CaseExpressionBranchAst> {
  PARSE_ONCE(p1, ParseBooleanComparisonOp)
  PARSE_ONE_OR_MORE(
    p2, ParseCaseExpressionPatternVariantExpression, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  return _CreateAst<CaseExpressionBranchAst>(p1, p2, nullptr, p3);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructure()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantDestructureArray,
    ParseCaseExpressionPatternVariantDestructureObject,
    ParseCaseExpressionPatternVariantDestructureTuple);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureArray()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ZERO_OR_MORE(
    p2, ParseCaseExpressionPatternNestedForDestructureArray, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<CasePatternVariantDestructureArrayAst>(
    p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureObject()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, ParseTypeExpressionSimple)
  PARSE_ONCE(p2, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(
    p3, ParseCaseExpressionPatternNestedForDestructureObject, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p4, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<CasePatternVariantDestructureObjectAst>(
    p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureTuple()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(
    p2, ParseCaseExpressionPatternNestedForDestructureTuple, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<CasePatternVariantDestructureTupleAst>(
    p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureSkipSingleArgument()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<TK_UNDERSCORE>);
  return _CreateAst<CasePatternVariantDestructureSkipSingleArgumentAst>(
    p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureSkipMultipleArguments()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_OPTIONAL(p2, ParseCaseExpressionPatternVariantSingleIdentifier);
  return _CreateAst<CasePatternVariantDestructureSkipMultipleArgumentsAst>(
    p1, p2);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantDestructureAttributeBinding()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(p2, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p3, ParseCaseExpressionPatternNestedForDestructureAttributeBinding);
  return _CreateAst<CasePatternVariantDestructureAttributeBindingAst>(
    p1, p3);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantSingleIdentifier()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantSingleIdentifierWithConvention,
    ParseCaseExpressionPatternVariantSingleIdentifierWithoutConvention);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantSingleIdentifierWithConvention()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, ParseConvention);
  PARSE_ONCE(p2, ParseIdentifier);
  return _CreateAst<CasePatternVariantSingleIdentifierAst>(p1, nullptr, p2, nullptr);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantSingleIdentifierWithoutConvention()
  -> Unique<CasePatternVariantAst> {
  PARSE_OPTIONAL(p1, _ParseTok<KW_MUT>);
  PARSE_ONCE(p2, ParseIdentifier);
  return _CreateAst<CasePatternVariantSingleIdentifierAst>(nullptr, p1, p2, nullptr);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantSingleIdentifierAliasable()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, ParseCaseExpressionPatternVariantSingleIdentifier);
  PARSE_OPTIONAL(p2, ParseLocalVariableSingleIdentifierAlias);
  p1->To<CasePatternVariantSingleIdentifierAst>()->Alias = std::move(p2);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantLiteral()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, LiteralAst, ParseLiteralFloat, ParseLiteralInteger, ParseLiteralChar,
    ParseLiteralString, ParseLiteralBoolean);
  return _CreateAst<CasePatternVariantLiteralAst>(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantExpression()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, ParseExpression);
  return _CreateAst<CasePatternVariantExpressionAst>(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantElse()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<KW_ELSE>);
  return _CreateAst<CasePatternVariantElseAst>(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternVariantElseCase()
  -> Unique<CasePatternVariantAst> {
  PARSE_ONCE(p1, _ParseTok<KW_ELSE>);
  PARSE_ONCE(p2, ParseCaseExpression);
  return _CreateAst<CasePatternVariantElseCaseAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternNestedForDestructureArray()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantDestructureSkipSingleArgument,
    ParseCaseExpressionPatternVariantDestructureSkipMultipleArguments,
    ParseCaseExpressionPatternVariantDestructureArray,
    ParseCaseExpressionPatternVariantDestructureTuple,
    ParseCaseExpressionPatternVariantDestructureObject,
    ParseCaseExpressionPatternVariantSingleIdentifier,
    ParseCaseExpressionPatternVariantLiteral);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternNestedForDestructureObject()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantDestructureAttributeBinding,
    ParseCaseExpressionPatternVariantDestructureSkipMultipleArguments,
    ParseCaseExpressionPatternVariantSingleIdentifierAliasable);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternNestedForDestructureTuple()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantDestructureSkipSingleArgument,
    ParseCaseExpressionPatternVariantDestructureSkipMultipleArguments,
    ParseCaseExpressionPatternVariantDestructureArray,
    ParseCaseExpressionPatternVariantDestructureTuple,
    ParseCaseExpressionPatternVariantDestructureObject,
    ParseCaseExpressionPatternVariantSingleIdentifier,
    ParseCaseExpressionPatternVariantLiteral);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseCaseExpressionPatternNestedForDestructureAttributeBinding()
  -> Unique<CasePatternVariantAst> {
  PARSE_ALTERNATE(
    p1, CasePatternVariantAst,
    ParseCaseExpressionPatternVariantDestructureArray,
    ParseCaseExpressionPatternVariantDestructureObject,
    ParseCaseExpressionPatternVariantDestructureTuple,
    ParseCaseExpressionPatternVariantLiteral);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParsePatternGuard()
  -> Unique<PatternGuardAst> {
  PARSE_ONCE(p1, _ParseTok<KW_AND>);
  PARSE_ONCE(p2, ParseExpression);
  return _CreateAst<PatternGuardAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseBooleanComparisonOp()
  -> lex::Token {
  return _ParseAnyTok<TK_EQ, TK_NE, TK_LE, TK_GE, TK_LT, TK_GT>();
}

auto spp::parse::ParserSpp::ParseLoopExpression()
  -> Unique<LoopExpressionAst> {
  PARSE_ALTERNATE(
    p1, LoopExpressionAst, ParseLoopConditionalExpression,
    ParseLoopIterableExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLoopConditionalExpression()
  -> Unique<LoopConditionalExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_LOOP>);
  PARSE_ONCE(p2, ParseExpression);
  PARSE_ONCE(p3, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  PARSE_OPTIONAL(p4, ParseLoopElseStatement);
  return _CreateAst<LoopConditionalExpressionAst>(p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParseLoopIterableExpression()
  -> Unique<LoopIterableExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_LOOP>);
  PARSE_ONCE(p2, ParseLocalVariable);
  PARSE_ONCE(p3, _ParseTok<KW_IN>);
  PARSE_ONCE(p4, ParseExpression);
  PARSE_ONCE(p5, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  PARSE_OPTIONAL(p6, ParseLoopElseStatement);
  return _CreateAst<LoopIterableExpressionAst>(p1, p2, p4, p5, p6);
}

auto spp::parse::ParserSpp::ParseLoopElseStatement()
  -> Unique<LoopElseStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_ELSE>);
  PARSE_ONCE(p2, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); })
  return _CreateAst<LoopElseStatementAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseGenExpression()
  -> Unique<GenExpressionAst> {
  PARSE_ALTERNATE(
    p1, GenExpressionAst, ParseGenExpressionWithExpression,
    ParseGenExpressionWithoutExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseGenExpressionWithExpression()
  -> Unique<GenExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_GEN>);
  PARSE_OPTIONAL(p2, ParseConvention);
  PARSE_ONCE(p3, ParseExpression);
  return _CreateAst<GenExpressionAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseGenExpressionWithoutExpression()
  -> Unique<GenExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_GEN>);
  return _CreateAst<GenExpressionAst>(p1, nullptr, nullptr);
}

auto spp::parse::ParserSpp::ParseGenUnrollExpression()
  -> Unique<GenWithExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<KW_GEN>);
  PARSE_ONCE(p2, _ParseTok<KW_WITH>);
  PARSE_ONCE(p3, ParseExpression);
  return _CreateAst<GenWithExpressionAst>(p1, p3);
}

auto spp::parse::ParserSpp::ParseInnerScopeExpression(auto &&parser)
  -> Unique<InnerScopeExpressionAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_CURLY_BRACE>);
  PARSE_ZERO_OR_MORE(p2, parser, ParseNewline);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_CURLY_BRACE>);
  return _CreateAst<InnerScopeExpressionAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseStatement()
  -> Unique<StatementAst> {
  PARSE_ALTERNATE(
    p1, StatementAst, ParseTypeStatement, ParseLetStatement, ParseRetStatement,
    ParseExitStatement, ParseExitStatementWithValue, ParseSkipStatement,
    ParseAssignmentStatement, ParseGenUnrollExpression,
    ParseExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseAssignmentStatement()
  -> Unique<AssignmentStatementAst> {
  PARSE_ONE_OR_MORE(p1, ParseAssignmentTarget, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p2, _ParseTok<TK_ASSIGN>);
  PARSE_ONE_OR_MORE(p3, ParseExpression, _ParseTok<TK_COMMA>);
  return _CreateAst<AssignmentStatementAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseAssignmentTarget()
  -> Unique<ExpressionAst> {
  // Skip binary expression on lhs of assignment.
  PARSE_ONCE(p1, ParseAssignmentTargetPostfixExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseAssignmentTargetPostfixExpression()
  -> Unique<ExpressionAst> {
  PARSE_ONCE(p1, ParseAssignmentTargetPrimaryExpression);
  PARSE_ZERO_OR_MORE(
    p2, ParseAssignmentTargetPostfixExpressionOp);
  return genex::fold_left(
    p2 | genex::views::move, std::move(p1),
    [](Unique<ExpressionAst> &&acc, Unique<PostfixExpressionOperatorAst> &&x) {
      return _CreateAst<PostfixExpressionAst>(std::move(acc), std::move(x));
    });
}

auto spp::parse::ParserSpp::ParseAssignmentTargetPostfixExpressionOp()
  -> Unique<PostfixExpressionOperatorAst> {
  PARSE_ALTERNATE(
    p1, PostfixExpressionOperatorAst,
    ParsePostfixExpressionOpDeref, ParsePostfixExpressionOpFunctionCall,
    ParsePostfixExpressionOpRuntimeMemberAccess,
    ParsePostfixExpressionOpStaticMemberAccess,
    ParsePostfixExpressionOpSlice, ParsePostfixExpressionOpIndex);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseAssignmentTargetPrimaryExpression()
  -> Unique<ExpressionAst> {
  PARSE_ALTERNATE(
    p1, PrimaryExpressionAst, ParseIdentifier, ParseSelfIdentifier);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseRetStatement()
  -> Unique<RetStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_RET>);
  PARSE_OPTIONAL(p2, _ParseExpressionOnLine);
  return _CreateAst<RetStatementAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseExitStatement()
  -> Unique<LoopControlFlowStatementAst> {
  const auto p1 = _ParseExits();
  if (p1.Count == 0) { return nullptr; }
  if (_LineFeedAhead()) { return nullptr; }
  PARSE_ONCE(p2, _ParseTok<KW_SKIP>);
  return _CreateAst<LoopControlFlowStatementAst>(p1, p2, nullptr);
}

auto spp::parse::ParserSpp::ParseExitStatementWithValue()
  -> Unique<LoopControlFlowStatementAst> {
  const auto p1 = _ParseExits();
  if (p1.Count == 0) { return nullptr; }
  PARSE_OPTIONAL(p2, _ParseExpressionOnLine);
  return _CreateAst<LoopControlFlowStatementAst>(p1, nullptr, p2);
}

auto spp::parse::ParserSpp::_ParseExits()
  -> ExitRun {
  PARSE_OPTIONAL(p1, _ParseTok<KW_EXIT>);
  if (p1 == nullptr) { return {}; }
  auto exits = ExitRun{.First = p1, .Last = p1, .Count = 1};
  while (_Tokens[_Pos].Type == KW_EXIT and not _LineFeedAhead()) {
    exits.Last = _ParseTok<KW_EXIT>();
    ++exits.Count;
  }
  return exits;
}

auto spp::parse::ParserSpp::_ParseExpressionOnLine()
  -> Unique<ExpressionAst> {
  return _LineFeedAhead() ? nullptr : ParseExpression();
}

auto spp::parse::ParserSpp::ParseSkipStatement()
  -> Unique<LoopControlFlowStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_SKIP>);
  return _CreateAst<LoopControlFlowStatementAst>(ExitRun(), p1, nullptr);
}

auto spp::parse::ParserSpp::ParseUseStatement()
  -> Unique<UseStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_USE>);
  PARSE_ONCE(p2, ParseTypeExpressionSimple)
  return _CreateAst<UseStatementAst>(NO_ANNOTATIONS, p1, p2);
}

auto spp::parse::ParserSpp::ParseUseVarStatement()
  -> Unique<UseStatementVariableAst> {
  PARSE_ONCE(p1, _ParseTok<KW_USE>);
  PARSE_ONCE(p2, ParsePostfixExpressionStrictlyStaticAccessOne);
  return _CreateAst<UseStatementVariableAst>(NO_ANNOTATIONS, p1, p2);
}

auto spp::parse::ParserSpp::ParseTypeStatement()
  -> Unique<TypeStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_TYPE>);
  PARSE_ONCE(p2, ParseUpperIdentifier);
  PARSE_OPTIONAL(p3, ParseGenericParameterGroup);
  PARSE_ONCE(p4, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p5, ParseTypeExpression);
  return _CreateAst<TypeStatementAst>(
    NO_ANNOTATIONS, p1, TypeIdentifierAst::FromIdentifier(*p2), p3, p5);
}

auto spp::parse::ParserSpp::ParseCmpStatement()
  -> Unique<CmpStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CMP>);
  PARSE_ONCE(p2, ParseIdentifier);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  PARSE_ONCE(p5, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p6, ParseExpression);
  return _CreateAst<CmpStatementAst>(NO_ANNOTATIONS, p1, p2, p4, p6);
}

auto spp::parse::ParserSpp::ParseLetStatement()
  -> Unique<LetStatementAst> {
  PARSE_ALTERNATE(p1, LetStatementAst, ParseLetStatementInitialized, ParseLetStatementUninitialized);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLetStatementInitialized()
  -> Unique<LetStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_LET>);
  PARSE_ONCE(p2, ParseLocalVariable);
  PARSE_OPTIONAL(p3, ParseLetStatementInitializedExplicitType);
  PARSE_ONCE(p4, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p5, ParseExpression);
  return _CreateAst<LetStatementInitializedAst>(p1, p2, p3, p5);
}

auto spp::parse::ParserSpp::ParseLetStatementInitializedExplicitType()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_COLON>);
  PARSE_ONCE(p2, ParseTypeExpression);
  return FORWARD_AST(p2);
}

auto spp::parse::ParserSpp::ParseLetStatementUninitialized()
  -> Unique<LetStatementAst> {
  PARSE_ONCE(p1, _ParseTok<KW_LET>);
  PARSE_ONCE(p2, ParseLocalVariable);
  PARSE_ONCE(p3, _ParseTok<TK_COLON>);
  PARSE_ONCE(p4, ParseTypeExpression);
  return _CreateAst<LetStatementUninitializedAst>(p1, p2, p4);
}

auto spp::parse::ParserSpp::ParseLocalVariable()
  -> Unique<LocalVariableAst> {
  PARSE_ALTERNATE(
    p1, LocalVariableAst, ParseLocalVariableDestructureArray,
    ParseLocalVariableDestructureTuple, ParseLocalVariableDestructureObject,
    ParseLocalVariableSingleIdentifier);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureArray()
  -> Unique<LocalVariableDestructureArrayAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ZERO_OR_MORE(p2, ParseLocalVariableNestedForDestructureArray, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<LocalVariableDestructureArrayAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureObject()
  -> Unique<LocalVariableDestructureObjectAst> {
  PARSE_ONCE(p1, ParseTypeExpressionSimple);
  PARSE_ONCE(p2, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(p3, ParseLocalVariableNestedForDestructureObject, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p4, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<LocalVariableDestructureObjectAst>(p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureTuple()
  -> Unique<LocalVariableDestructureTupleAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(p2, ParseLocalVariableNestedForDestructureTuple, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<LocalVariableDestructureTupleAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureSkipSingleArgument()
  -> Unique<LocalVariableDestructureSkipSingleArgumentAst> {
  PARSE_ONCE(p1, _ParseTok<TK_UNDERSCORE>);
  return _CreateAst<LocalVariableDestructureSkipSingleArgumentAst>(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureSkipMultipleArguments()
  -> Unique<LocalVariableDestructureSkipMultipleArgumentsAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_OPTIONAL(p2, ParseLocalVariableSingleIdentifier);
  return _CreateAst<LocalVariableDestructureSkipMultipleArgumentsAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseLocalVariableDestructureAttributeBinding()
  -> Unique<LocalVariableDestructureAttributeBindingAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(p2, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p3, ParseLocalVariableNestedForDestructureAttributeBinding);
  return _CreateAst<LocalVariableDestructureAttributeBindingAst>(p1, p3);
}

auto spp::parse::ParserSpp::ParseLocalVariableSingleIdentifier()
  -> Unique<LocalVariableSingleIdentifierAst> {
  PARSE_OPTIONAL(p1, _ParseTok<KW_MUT>);
  PARSE_ONCE(p2, ParseIdentifier);
  return _CreateAst<LocalVariableSingleIdentifierAst>(p1, p2, nullptr);
}

auto spp::parse::ParserSpp::ParseLocalVariableSingleIdentifierAliasable()
  -> Unique<LocalVariableSingleIdentifierAst> {
  PARSE_ONCE(p1, ParseLocalVariableSingleIdentifier);
  PARSE_OPTIONAL(p2, ParseLocalVariableSingleIdentifierAlias);
  p1->Alias = std::move(p2);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableSingleIdentifierAlias()
  -> Unique<LocalVariableSingleIdentifierAliasAst> {
  PARSE_ONCE(p1, _ParseTok<KW_AS>);
  PARSE_ONCE(p2, ParseIdentifier);
  return _CreateAst<LocalVariableSingleIdentifierAliasAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseLocalVariableNestedForDestructureArray()
  -> Unique<LocalVariableAst> {
  PARSE_ALTERNATE(
    p1, LocalVariableAst, ParseLocalVariableDestructureSkipSingleArgument,
    ParseLocalVariableDestructureSkipMultipleArguments, ParseLocalVariableDestructureArray,
    ParseLocalVariableDestructureTuple, ParseLocalVariableDestructureObject,
    ParseLocalVariableSingleIdentifier);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableNestedForDestructureObject()
  -> Unique<LocalVariableAst> {
  PARSE_ALTERNATE(
    p1, LocalVariableAst, ParseLocalVariableDestructureSkipMultipleArguments,
    ParseLocalVariableDestructureAttributeBinding, ParseLocalVariableSingleIdentifierAliasable);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableNestedForDestructureTuple()
  -> Unique<LocalVariableAst> {
  PARSE_ALTERNATE(
    p1, LocalVariableAst, ParseLocalVariableDestructureSkipSingleArgument,
    ParseLocalVariableDestructureSkipMultipleArguments, ParseLocalVariableDestructureArray,
    ParseLocalVariableDestructureTuple, ParseLocalVariableDestructureObject,
    ParseLocalVariableSingleIdentifier);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLocalVariableNestedForDestructureAttributeBinding()
  -> Unique<LocalVariableAst> {
  PARSE_ALTERNATE(
    p1, LocalVariableAst, ParseLocalVariableDestructureArray,
    ParseLocalVariableDestructureTuple, ParseLocalVariableDestructureObject);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseConvention()
  -> Unique<ConventionAst> {
  PARSE_ALTERNATE(p1, ConventionAst, ParseConventionMut, ParseConventionRef);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseConventionRef()
  -> Unique<ConventionRefAst> {
  PARSE_ONCE(p1, ParseTokenBorrow);
  return _CreateAst<ConventionRefAst>(p1);
}

auto spp::parse::ParserSpp::ParseConventionMut()
  -> Unique<ConventionMutAst> {
  PARSE_ONCE(p1, ParseTokenBorrow);
  PARSE_ONCE(p2, _ParseTok<KW_MUT>);
  return _CreateAst<ConventionMutAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseObjectInitializer()
  -> Unique<ObjectInitializerAst> {
  PARSE_ONCE(p1, ParseTypeExpressionSimple);
  PARSE_ONCE(p2, ParseObjectInitializerArgumentGroup);
  auto ast = _CreateAst<ObjectInitializerAst>(p1, p2);
  ast->IsWritten = true;
  return ast;
}

auto spp::parse::ParserSpp::ParseObjectInitializerArgumentGroup()
  -> Unique<ObjectInitializerArgumentGroupAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ZERO_OR_MORE(p2, ParseObjectInitializerArgument, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<ObjectInitializerArgumentGroupAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseObjectInitializerArgument()
  -> Unique<ObjectInitializerArgumentAst> {
  PARSE_ALTERNATE(
    p1, ObjectInitializerArgumentAst, ParseObjectInitializerArgumentKeyword,
    ParseObjectInitializerArgumentShorthand);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseObjectInitializerArgumentKeyword()
  -> Unique<ObjectInitializerArgumentKeywordAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(p2, _ParseTok<TK_ASSIGN>);
  PARSE_ONCE(p3, ParseExpression);
  return _CreateAst<ObjectInitializerArgumentKeywordAst>(p1, p3);
}

auto spp::parse::ParserSpp::ParseObjectInitializerArgumentShorthand()
  -> Unique<ObjectInitializerArgumentShorthandAst> {
  PARSE_OPTIONAL(p1, _ParseTok<TK_DOUBLE_DOT>);
  PARSE_ONCE(p2, ParseExpression);
  return _CreateAst<ObjectInitializerArgumentShorthandAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseClosureExpression()
  -> Unique<ClosureExpressionAst> {
  PARSE_ALTERNATE(
    p1, ClosureExpressionAst, ParseClosureExpressionWithReturnType,
    ParseClosureExpressionWithoutReturnType);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseClosureExpressionWithReturnType()
  -> Unique<ClosureExpressionAst> {
  PARSE_OPTIONAL(p1, _ParseTok<KW_COR>);
  PARSE_ONCE(p2, ParseClosureExpressionParameterAndCaptureGroup);
  PARSE_ONCE(p3, _ParseTok<TK_ARROW_RIGHT>);
  PARSE_ONCE(p4, ParseTypeExpression);
  PARSE_ONCE(p5, [this] { return ParseInnerScopeExpression([this] { return ParseStatement(); }); });
  return _CreateAst<ClosureExpressionAst>(p1, p2, p4, p5);
}

auto spp::parse::ParserSpp::ParseClosureExpressionWithoutReturnType()
  -> Unique<ClosureExpressionAst> {
  PARSE_OPTIONAL(p1, _ParseTok<KW_COR>);
  PARSE_ONCE(p2, ParseClosureExpressionParameterAndCaptureGroup);
  PARSE_ONCE(p3, ParseExpression);
  return _CreateAst<ClosureExpressionAst>(p1, p2, nullptr, p3);
}

auto spp::parse::ParserSpp::ParseClosureExpressionCaptureGroup()
  -> Unique<ClosureExpressionCaptureGroupAst> {
  PARSE_ONCE(p1, _ParseTok<KW_CAPS>);
  PARSE_ONE_OR_MORE(p2, ParseClosureExpressionCapture, _ParseTok<TK_COMMA>);
  return _CreateAst<ClosureExpressionCaptureGroupAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseClosureExpressionCapture()
  -> Unique<ClosureExpressionCaptureAst> {
  PARSE_OPTIONAL(p1, ParseConvention);
  PARSE_ALTERNATE(p2, IdentifierAst, ParseIdentifier, ParseSelfIdentifier);
  return _CreateAst<ClosureExpressionCaptureAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseClosureExpressionParameterAndCaptureGroup()
  -> Unique<ClosureExpressionParameterAndCaptureGroupAst> {
  PARSE_ONCE(p1, ParseTokenVerticalBar);
  PARSE_ONCE(p2, ParseClosureExpressionParameterGroup);
  PARSE_OPTIONAL(p3, ParseClosureExpressionCaptureGroup);
  PARSE_ONCE(p4, ParseTokenVerticalBar);
  return _CreateAst<ClosureExpressionParameterAndCaptureGroupAst>(p1, p2, p3, p4);
}

auto spp::parse::ParserSpp::ParseClosureExpressionParameterGroup()
  -> Unique<FunctionParameterGroupAst> {
  PARSE_ZERO_OR_MORE(p1, ParseClosureExpressionParameter, _ParseTok<TK_COMMA>);
  return _CreateAst<FunctionParameterGroupAst>(nullptr, p1, nullptr);
}

auto spp::parse::ParserSpp::ParseClosureExpressionParameter()
  -> Unique<FunctionParameterAst> {
  PARSE_ONCE(p1, ParseFunctionParameterRequired);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseTypeExpression()
  -> Unique<TypeAst> {
  return _Memoised(_TypeExpressionMemo, [this] -> Unique<TypeAst> {
    return ParseBinaryTypeExpression();
  });
}

auto spp::parse::ParserSpp::ParseBinaryTypeExpression()
  -> Unique<TypeAst> {
  PARSE_ONCE(lhs, ParseUnaryTypeExpression);

  // "or" is the only binary type operator.
  while (_Tokens[_Pos].Type == KW_OR) {
    const auto saved = _Pos++;
    auto rhs = ParseUnaryTypeExpression();
    if (rhs == nullptr) {
      _Pos = saved;
      break;
    }

    // A variant's members are a list of types, so a type pack may be one of
    // them ("Bool or Rest").
    lhs->LastTypePart()->MarkPackPosition();
    rhs->LastTypePart()->MarkPackPosition();
    // "A or B" is "Var[A, B]".
    const auto pos = lhs->PosStart();
    auto members = Vec<Shared<TypeAst>>();
    members.emplace_back(shared_cast<TypeAst>(std::move(lhs)));
    members.emplace_back(shared_cast<TypeAst>(std::move(rhs)));
    lhs = AstClone(asts::generate::common_types::VariantType(pos, std::move(members)));
  }

  // "A and B" would be an intersection type, which the language does not have:
  // the type ends before the "and", which is reported if nothing else can read
  // it.
  if (_Tokens[_Pos].Type == KW_AND) {
    _StoreSpecificError(_Pos, "Intersection types (\"A and B\") are not supported");
  }
  return lhs;
}

auto spp::parse::ParserSpp::ParseUnaryTypeExpression()
  -> Unique<TypeAst> {
  PARSE_OPTIONAL(p1, ParseUnaryTypeExpressionOpBorrow)
  PARSE_OPTIONAL(p2, _ParseTok<KW_DYN>)

  // Only a named type can be "dyn", as only one can be a super class.
  auto inner = p2 != nullptr ? ParsePostfixTypeExpression() : ParsePrimaryTypeExpression();
  if (inner == nullptr) { return nullptr; }
  if (p2 != nullptr) {
    inner = AstClone(asts::generate::common_types::DynType(
      p2.PosStart(), shared_cast<TypeAst>(std::move(inner))));
  }
  if (p1 == nullptr) { return inner; }
  return _CreateAst<TypeUnaryExpressionAst>(
    unique_cast<TypeUnaryExpressionOperatorAst>(std::move(p1)), std::move(inner));
}

auto spp::parse::ParserSpp::ParsePrimaryTypeExpression()
  -> Unique<TypeAst> {
  PARSE_ALTERNATE(
    p1, TypeAst, ParseTypeNever, ParseTypeParenthesisedExpression, ParseTypeArray, ParseTypeTuple,
    ParsePostfixTypeExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseUnaryTypeExpressionOp()
  -> Unique<TypeUnaryExpressionOperatorAst> {
  PARSE_ALTERNATE(
    p1, TypeUnaryExpressionOperatorAst, ParseUnaryTypeExpressionOpBorrow,
    ParseUnaryTypeExpressionOpNamespace);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseUnaryTypeExpressionOpBorrow()
  -> Unique<TypeUnaryExpressionOperatorBorrowAst> {
  PARSE_ONCE(p1, ParseConvention);
  return _CreateAst<TypeUnaryExpressionOperatorBorrowAst>(p1);
}

auto spp::parse::ParserSpp::ParseUnaryTypeExpressionOpNamespace()
  -> Unique<TypeUnaryExpressionOperatorNamespaceAst> {
  PARSE_ONCE(p1, ParseIdentifier);
  PARSE_ONCE(_a, _ParseTok<TK_DOUBLE_COLON>);
  return _CreateAst<TypeUnaryExpressionOperatorNamespaceAst>(p1);
}

auto spp::parse::ParserSpp::ParsePostfixTypeExpression()
  -> Unique<TypeAst> {
  // A whole path ("std::A::B"), which a "&" or "dyn" before it is over: "&A::B"
  // borrows "A::B".
  PARSE_ZERO_OR_MORE(p1, ParseUnaryTypeExpressionOp);
  PARSE_ONCE(p2, [this] { return unique_cast<TypeAst>(ParseTypeIdentifier()); });
  PARSE_ZERO_OR_MORE(p3, ParsePostfixTypeExpressionOp);
  auto named = genex::fold_left(
    p1 | genex::views::move_reverse, std::move(p2),
    [](Unique<TypeAst> &&acc, Unique<TypeUnaryExpressionOperatorAst> &&x) {
      return _CreateAst<TypeUnaryExpressionAst>(x, std::move(acc));
    });
  return genex::fold_left(
    p3 | genex::views::move, std::move(named),
    [](Unique<TypeAst> &&acc, Unique<TypePostfixExpressionOperatorAst> &&x) {
      return _CreateAst<TypePostfixExpressionAst>(std::move(acc), x);
    });
}

auto spp::parse::ParserSpp::ParsePostfixTypeExpressionOp()
  -> Unique<TypePostfixExpressionOperatorAst> {
  PARSE_ALTERNATE(
    p1, TypePostfixExpressionOperatorAst,
    ParsePostfixTypeExpressionOpNested);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParsePostfixTypeExpressionOpNested()
  -> Unique<TypePostfixExpressionOperatorNestedTypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_DOUBLE_COLON>);
  PARSE_ONCE(p2, ParseTypeIdentifier);
  return _CreateAst<TypePostfixExpressionOperatorNestedTypeAst>(p1, p2);
}

auto spp::parse::ParserSpp::ParseTypeParenthesisedExpression()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ONCE(p2, ParseTypeExpression);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return FORWARD_AST(p2);
}

auto spp::parse::ParserSpp::ParseTypeNever()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_EXCLAMATION_MARK>);
  return AstClone(asts::generate::common_types::NeverType(p1.PosStart()));
}

auto spp::parse::ParserSpp::ParseTypeExpressionSimple()
  -> Unique<TypeAst> {
  PARSE_OPTIONAL(p1, ParseUnaryTypeExpressionOpBorrow)
  PARSE_ONCE(p2, ParsePostfixTypeExpression);
  if (p1 == nullptr) { return FORWARD_AST(p2); }
  return _CreateAst<TypeUnaryExpressionAst>(
    unique_cast<TypeUnaryExpressionOperatorAst>(std::move(p1)), std::move(p2));
}

auto spp::parse::ParserSpp::ParseTypeIdentifier()
  -> Unique<TypeIdentifierAst> {
  PARSE_ONCE(p1, _ParseLexeme<LX_TYPE_IDENTIFIER>);
  PARSE_OPTIONAL(p2, ParseGenericArgumentGroup);
  auto t = _CreateAst<TypeIdentifierAst>(p1.PosStart(), Str(p1.Text), p2);
  t->MarkSourceWritten();
  return t;
}

auto spp::parse::ParserSpp::ParseTypeArray()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ONCE(p2, ParseTypeExpression);
  PARSE_ONCE(p3, _ParseTok<TK_SEMICOLON>);
  PARSE_ONCE(p4, ParseExpression);
  PARSE_ONCE(p5, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _WrittenShorthand(asts::generate::common_types::ArrayType(
    p1.PosStart(), shared_cast<TypeAst>(std::move(p2)), std::move(p4)));
}

auto spp::parse::ParserSpp::ParseTypeTuple()
  -> Unique<TypeAst> {
  PARSE_ALTERNATE(
    p1, TypeAst, ParseTypeTuple0Types, ParseTypeTuple1Types, ParseTypeTupleNTypes);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseTypeTuple0Types()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  auto p2 = Vec<Shared<TypeAst>>();
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _WrittenShorthand(asts::generate::common_types::TupleType(
    p1.PosStart(), std::move(p2)));
}

auto spp::parse::ParserSpp::ParseTypeTuple1Types()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ONCE(p2, ParseTypeExpression);
  PARSE_ONCE(p3, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p4, _ParseTok<TK_RIGHT_PARENTHESIS>);

  auto temp = Vec<Shared<TypeAst>>();
  p2->LastTypePart()->MarkPackPosition();
  temp.emplace_back(shared_cast<TypeAst>(std::move(p2)));
  return _WrittenShorthand(asts::generate::common_types::TupleType(
    p1.PosStart(), std::move(temp)));
}

auto spp::parse::ParserSpp::ParseTypeTupleNTypes()
  -> Unique<TypeAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_TWO_OR_MORE(p2, ParseTypeExpression, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);

  auto temp = Vec<Shared<TypeAst>>();
  for (auto &&x : p2) {
    x->LastTypePart()->MarkPackPosition();
    temp.emplace_back(shared_cast<TypeAst>(std::move(x)));
  }
  return _WrittenShorthand(asts::generate::common_types::TupleType(
    p1.PosStart(), std::move(temp)));
}

auto spp::parse::ParserSpp::_WrittenShorthand(
  Shared<asts::TypeAst> const &type) -> Unique<asts::TypeAst> {
  auto written = AstClone(type);
  written->LastTypePart()->MarkSourceWritten();
  return written;
}

auto spp::parse::ParserSpp::ParseIdentifier()
  -> Unique<IdentifierAst> {
  PARSE_ONCE(p1, _ParseLexeme<LX_IDENTIFIER>);
  return _CreateAst<IdentifierAst>(p1.PosStart(), Str(p1.Text));
}

auto spp::parse::ParserSpp::ParseNumericIdentifier()
  -> Unique<IdentifierAst> {
  // The number of an element ("p.0"), so digits alone.
  if (_IsDecimal(_Pos)) {
    PARSE_ONCE(p1, _ParseLexeme<LX_NUMBER>);
    return _CreateAst<IdentifierAst>(p1.PosStart(), Str(p1.Text));
  }
  _StoreExpected(LX_NUMBER);
  return nullptr;
}

auto spp::parse::ParserSpp::ParseSelfIdentifier()
  -> Unique<IdentifierAst> {
  PARSE_ONCE(p1, _ParseTok<KW_SELF>);
  return _CreateAst<IdentifierAst>(p1.PosStart(), Str(p1.Text()));
}

auto spp::parse::ParserSpp::ParseUpperIdentifier()
  -> Unique<IdentifierAst> {
  PARSE_ONCE(p1, _ParseLexeme<LX_TYPE_IDENTIFIER>);
  return _CreateAst<IdentifierAst>(p1.PosStart(), Str(p1.Text));
}

auto spp::parse::ParserSpp::ParseIdentifierAsExpression()
  -> Unique<ExpressionAst> {
  PARSE_ALTERNATE(p1, IdentifierAst, ParseIdentifier, ParseSelfIdentifier);
  return unique_cast<ExpressionAst>(std::move(p1));
}

auto spp::parse::ParserSpp::ParseLiteral()
  -> Unique<LiteralAst> {
  PARSE_ALTERNATE(
    p1, LiteralAst, ParseLiteralChar, ParseLiteralString, ParseLiteralFloat, ParseLiteralInteger,
    ParseLiteralBoolean,
    ParseLiteralTupleSpread,
    [this] { return ParseLiteralTuple([this] { return ParseLiteralTupleElement(); }); },
    [this] { return ParseLiteralArray([this] { return ParseExpression(); }); });
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLiteralChar()
  -> Unique<CharLiteralAst> {
  PARSE_OPTIONAL(p1, ParseBytePrefixType)
  PARSE_ONCE(p2, _ParseLexeme<LX_CHAR>);
  return _CreateAst<CharLiteralAst>(p1 != nullptr, p2);
}

auto spp::parse::ParserSpp::ParseLiteralString()
  -> Unique<StringLiteralAst> {
  PARSE_OPTIONAL(p1, ParseBytePrefixType)
  PARSE_ONCE(p2, _ParseLexeme<LX_STRING>);
  return _CreateAst<StringLiteralAst>(p1 != nullptr, p2);
}

auto spp::parse::ParserSpp::ParseLiteralFloat()
  -> Unique<FloatLiteralAst> {
  PARSE_OPTIONAL(p1, ParseNumericPrefixOp);

  // The lexer makes no floats ("p.1.0" has none), so "1.5_f32" is a number, a
  // "." and a number, written together.
  if (not _IsDecimal(_Pos) or _Tokens[_Pos + 1].Type != TK_DOT) { return nullptr; }
  auto const &frac = _Tokens[_Pos + 2];
  if (_Tokens[_Pos + 1].AfterBlank or frac.AfterBlank or frac.Type != LX_NUMBER) { return nullptr; }
  PARSE_ONCE(p2, _ParseLexeme<LX_NUMBER>);
  PARSE_ONCE(p3, _ParseTok<TK_DOT>);
  PARSE_ONCE(p4, _ParseLexeme<LX_NUMBER>);
  const auto number = _SplitSuffix(p4, true);
  if (not number.has_value()) { return nullptr; }
  const auto [digits, suffix] = *number;
  return _CreateAst<FloatLiteralAst>(p1, p2, digits, Str(suffix.Text), p4.PosEnd());
}

auto spp::parse::ParserSpp::ParseLiteralInteger()
  -> Unique<IntegerLiteralAst> {
  PARSE_OPTIONAL(p1, ParseNumericPrefixOp);
  PARSE_ONCE(p2, _ParseLexeme<LX_NUMBER>);
  const auto number = _SplitSuffix(p2, false);
  if (not number.has_value()) { return nullptr; }
  const auto [digits, suffix] = *number;
  return _CreateAst<IntegerLiteralAst>(p1, digits, Str(suffix.Text), p2.PosEnd());
}

auto spp::parse::ParserSpp::ParseLiteralBoolean()
  -> Unique<BooleanLiteralAst> {
  const auto p1 = _ParseAnyTok<KW_TRUE, KW_FALSE>();
  if (p1 == nullptr) { return nullptr; }
  return _CreateAst<BooleanLiteralAst>(p1);
}

auto spp::parse::ParserSpp::ParseLiteralTuple(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<TupleLiteralAst> {
  auto parser_1 = [elem_parser, this] mutable { return ParseLiteralTuple1Element(std::move(elem_parser)); };
  auto parser_n = [elem_parser, this] mutable { return ParseLiteralTupleNElements(std::move(elem_parser)); };
  PARSE_ALTERNATE(p1, TupleLiteralAst, parser_1, parser_n);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLiteralArray(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<LiteralAst> {
  auto parser_e = [elem_parser, this] mutable { return ParseLiteralArrayExplicitElements(std::move(elem_parser)); };
  auto parser_r = [elem_parser, this] mutable { return ParseLiteralArrayRepeatedElement(std::move(elem_parser)); };
  PARSE_ALTERNATE(p1, LiteralAst, parser_e, parser_r);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseNumericPrefixOp()
  -> lex::Token {
  return _ParseAnyTok<TK_ADD, TK_SUB>();
}

auto spp::parse::ParserSpp::ParseBytePrefixType()
  -> lex::Lexeme {
  // The "b" of b"x" and b'x', which touches the quote.
  if (_Tokens[_Pos].Type != LX_IDENTIFIER or _TextOf(_Pos) != "b") { return nullptr; }
  auto const &quoted = _Tokens[_Pos + 1];
  if (quoted.AfterBlank or (
    quoted.Type != LX_STRING and quoted.Type != LX_CHAR)) { return nullptr; }
  return _ParseLexeme<LX_IDENTIFIER>();
}

auto spp::parse::ParserSpp::ParseLiteralTuple1Element(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<TupleLiteralAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ONCE(p2, std::move(elem_parser));
  PARSE_ONCE(p3, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p4, _ParseTok<TK_RIGHT_PARENTHESIS>);

  auto temp = Vec<decltype(p2)>();
  temp.emplace_back(std::move(p2));
  return _CreateAst<TupleLiteralAst>(p1, temp, p4);
}

auto spp::parse::ParserSpp::ParseLiteralTupleNElements(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<TupleLiteralAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_TWO_OR_MORE(p2, elem_parser, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  return _CreateAst<TupleLiteralAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::ParseLiteralTupleElement()
  -> Unique<ExpressionAst> {
  PARSE_ALTERNATE(p1, ExpressionAst, ParseSpreadExpression, ParseExpression);
  return FORWARD_AST(p1);
}

auto spp::parse::ParserSpp::ParseLiteralTupleSpread()
  -> Unique<TupleLiteralAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_PARENTHESIS>);
  PARSE_ONCE(p2, ParseSpreadExpression);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_PARENTHESIS>);
  auto temp = Vec<Unique<ExpressionAst>>();
  temp.emplace_back(std::move(p2));
  return _CreateAst<TupleLiteralAst>(p1, temp, p3);
}

auto spp::parse::ParserSpp::ParseLiteralArrayRepeatedElement(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<ArrayLiteralRepeatedElementAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ONCE(p2, elem_parser);
  PARSE_ONCE(p3, _ParseTok<TK_SEMICOLON>);
  PARSE_ONCE(p4, ParseExpression);
  PARSE_ONCE(p5, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<ArrayLiteralRepeatedElementAst>(p1, p2, p3, p4, p5);
}

auto spp::parse::ParserSpp::ParseLiteralArrayExplicitElements(
  Func<Unique<ExpressionAst>()> &&elem_parser)
  -> Unique<ArrayLiteralExplicitElementsAst> {
  PARSE_ONCE(p1, _ParseTok<TK_LEFT_SQUARE_BRACKET>);
  PARSE_ONE_OR_MORE(p2, elem_parser, _ParseTok<TK_COMMA>);
  PARSE_ONCE(p3, _ParseTok<TK_RIGHT_SQUARE_BRACKET>);
  return _CreateAst<ArrayLiteralExplicitElementsAst>(p1, p2, p3);
}

auto spp::parse::ParserSpp::_IsDecimal(const std::size_t index) const
  -> bool {
  return _Tokens[index].Type == LX_NUMBER
    and _TextOf(index).find_first_not_of(kDecChars) == StrView::npos;
}

auto spp::parse::ParserSpp::_SplitSuffix(
  const lex::Lexeme number, const bool is_float)
  -> Opt<Pair<lex::Lexeme, lex::Lexeme>> {
  using namespace std::string_literals;
  const auto text = number.Text;
  const auto split = std::min(text.find('_'), text.length());

  // The digits, after a "0b", "0o" or "0x" for an integer.
  auto digits = text.substr(0, split);
  auto allowed = kDecChars;
  if (not is_float and digits.starts_with("0b")) { allowed = kBinChars; }
  else if (not is_float and digits.starts_with("0o")) { allowed = kOctChars; }
  else if (not is_float and digits.starts_with("0x")) { allowed = kHexChars; }
  if (allowed != kDecChars) { digits.remove_prefix(2); }
  if (digits.empty() or digits.find_first_not_of(allowed) != StrView::npos) {
    _StoreSpecificError(_Pos - 1, "'" + Str(text) + "' is not a number");
    return Nullopt;
  }

  if (split == text.length()) { return Pair(number, lex::Lexeme()); }
  const auto name = text.substr(split + 1);
  const auto type = utils::numbers::SuffixToType(name);
  if (type == nullptr or type->IsFloat != is_float) {
    _StoreSpecificError(
      _Pos - 1, "'_" + Str(name) + "' is not a suffix of "s + (is_float ? "a float" : "an integer"));
    return Nullopt;
  }
  return Pair(
    lex::Lexeme(number.PosStart(), text.substr(0, split)),
    lex::Lexeme(number.PosStart() + split + 1, name));
}

auto spp::parse::ParserSpp::ParseNewline()
  -> lex::Token {
  // Nothing is taken: the item after the separator is what moves on.
  if (_LineFeedAhead()) { return lex::Token(TK_NEWLINE, _PositionOf(_Pos)); }
  _StoreExpected(TK_NEWLINE);
  return nullptr;
}

auto spp::parse::ParserSpp::ParseTokenVerticalBar()
  -> lex::Token {
  return _TakeTok(TK_BIT_IOR, TK_VERTICAL_BAR);
}

auto spp::parse::ParserSpp::ParseTokenBorrow()
  -> lex::Token {
  return _TakeTok(TK_BIT_AND, TK_BORROW);
}

auto spp::parse::ParserSpp::_TakeTok(const lex::SppTokenType kind, const lex::SppTokenType as)
  -> lex::Token {
  if (_Tokens[_Pos].Type != kind) {
    _StoreExpected(as);
    return nullptr;
  }
  return lex::Token::Written(as, _PositionOf(_Pos++));
}

auto spp::parse::ParserSpp::_TakeLexeme(const lex::SppTokenType kind)
  -> lex::Lexeme {
  if (_Tokens[_Pos].Type != kind) {
    _StoreExpected(kind);
    return nullptr;
  }
  const auto pos = _Pos++;
  return lex::Lexeme(_PositionOf(pos), _TextOf(pos));
}

auto spp::parse::ParserSpp::_StoreExpected(const lex::SppTokenType kind) const
  -> void {
  // Short of the furthest failure, nothing is recorded; the message is built only for a new furthest one.
  if (_Pos < _ErrorBuilder->Pos) { return; }
  if (_Pos > _ErrorBuilder->Pos) {
    _ErrorBuilder->WithArgs(_UnexpectedMessage());
    _ErrorBuilder->Tokens.reset();
    _ErrorBuilder->Pos = _Pos;
  }
  _ErrorBuilder->Tokens.set(static_cast<std::size_t>(kind));
}

auto spp::parse::ParserSpp::_UnexpectedMessage() const
  -> Str {
  using namespace std::string_literals;
  const auto text = _TextOf(_Pos);
  switch (_Tokens[_Pos].Type) {
    case SP_EOF: return "Expected £, got the end of the file";
    case SP_UNCLOSED:
      return "This "s + (text == "\"" ? "string" : "character literal") + " is never closed";
    default: break;
  }

  // A string over several lines is named by its first.
  const auto line_end = text.find('\n');
  return "Expected £, got '" + Str(text.substr(0, line_end)) + (line_end != StrView::npos ? ".." : "") + "'";
}

auto spp::parse::ParserSpp::_StoreSpecificError(
  const std::size_t pos,
  Str &&err_str) const
  -> void {
  if (pos >= _ErrorBuilder->Pos) {
    _ErrorBuilder->WithArgs(std::move(err_str));
    _ErrorBuilder->Tokens.reset();
    _ErrorBuilder->Pos = pos;
  }
}

template <typename T>
auto spp::parse::ParserSpp::_Memoised(
  Map<std::size_t, _Memo<T>> &memo,
  auto &&parse)
  -> Unique<T> {
  const auto start = _Pos;
  const auto seen = memo.find(start);
  const auto asked = seen != memo.end();
  if (asked and not seen->second.Parsed) {
    _Pos = seen->second.End;
    return nullptr;
  }
  if (asked and seen->second.Copy != nullptr) {
    _Pos = seen->second.End;
    return AstClone(seen->second.Copy);
  }

  // Looked up again after the parse, which adds entries of its own.
  auto ast = parse();
  auto &entry = memo[start];
  entry.Parsed = ast != nullptr;
  entry.End = _Pos;
  if (asked and ast != nullptr) { entry.Copy = AstClone(ast); }
  return ast;
}

auto spp::parse::ParserSpp::_LineFeedAhead() const
  -> bool {
  return _Tokens[_Pos].AfterNewline;
}

SPP_MOD_END
