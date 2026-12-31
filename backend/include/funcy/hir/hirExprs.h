#ifndef HIR_EXPR
#error "This is a X-macro, define HIR_EXPR(kind, class) before using this file"
#endif
/*
 This macro maps enum into class.
*/
HIR_EXPR(Func,  FuncRefExpr)
HIR_EXPR(Caf,   CafRefExpr)
HIR_EXPR(Blt,   BltRefExpr)
HIR_EXPR(Loc,   LocRefExpr)
HIR_EXPR(App,   AppExpr)
HIR_EXPR(Let,   LetExpr)
HIR_EXPR(If,    IfExpr)
HIR_EXPR(Match, MatchExpr)
HIR_EXPR(Pack,  PackExpr)
HIR_EXPR(I32,   I32Expr)
HIR_EXPR(I64,   I64Expr)
HIR_EXPR(F32,   F32Expr)
HIR_EXPR(F64,   F64Expr)
HIR_EXPR(Char,  CharExpr)
HIR_EXPR(Tensor, TensorExpr)
HIR_EXPR(True,  TrueExpr)
HIR_EXPR(False, FalseExpr)
HIR_EXPR(Unit,  UnitExpr)
HIR_EXPR(World, WorldExpr)
HIR_EXPR(Error, ErrorExpr)
#undef HIR_EXPR