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
HIR_EXPR(Int,   IntExpr)
HIR_EXPR(Char,  CharExpr)
HIR_EXPR(True,  TrueExpr)
HIR_EXPR(False, FalseExpr)
HIR_EXPR(Unit,  UnitExpr)
HIR_EXPR(World, WorldExpr)
HIR_EXPR(Error, ErrorExpr)
#undef HIR_EXPR