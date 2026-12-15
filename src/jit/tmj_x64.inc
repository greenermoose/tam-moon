/* Register names shared by both x86-64 code generators. All five are
 * callee-saved, so calls into C preserve them. */
|.define BASE, rbx        // first slot of the current frame
|.define L, r12           // lua_State
|.define CI, r13          // current CallInfo
|.define CL, r14          // current closure
|.define CELLS, r15       // this function's TmjCells
|.define FRAMESIZE, 40
