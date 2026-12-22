if exists("b:current_syntax")
    finish
endif

syn keyword flKeyword import
syn keyword flKeyword infixl infixr
syn keyword flKeyword let letrec in match do if then else
syn keyword flKeyword type data newtype
syn keyword flKeyword class inst where
syn keyword flType i32 i64 f32 f64
syn keyword flType char bool file
syn keyword flType str IO Option Result
syn keyword flLiteral true false error
syn keyword flLiteral Some None Ok Err

syn match flNumber display "[0-9]\+\(i32\|i64\)\?"
syn match flNumber display "[0-9]\+\.[0-9]\+\(f32\|f64\)\?"
syn match flIdent display "[A-Za-z][A-Za-z0-9_']*"
syn match flBuiltin display "#[a-z][a-z0-9_]*"
syn match flChar display "'\([^'\\]\|\\[ntr\\']\)'"
syn region flString start=+"+ skip=+\\\\\|\\"+ end=+"+ oneline
syn match flOperator display "[~!@$%^&*:<>=\-+|/\.?\\]"
syn match flConstructor display "\<[A-Z][A-Za-z0-9_']*"
syn match flFunction display "^[A-Za-z][A-Za-z0-9_']*"
syn match flInfix display "`[A-Za-z][A-Za-z0-9_']*`"

syn match flComment display "--.*$"

hi def link flComment Comment
hi def link flKeyword Keyword
hi def link flLiteral Constant
hi def link flChar Character
hi def link flString String
hi def link flNumber Number
hi def link flOperator Operator
hi def link flBuiltin Macro
hi def link flFunction Function
hi def link flInfix Special
hi def link flType Type
hi def link flConstructor Type

let b:current_syntax = "fl"
