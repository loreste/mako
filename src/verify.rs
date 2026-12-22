//! `mako prove`: static proof of contracts, index bounds and division.
//!
//! Each function is executed symbolically and every obligation is handed to z3.
//! Proofs are modular: a call assumes the callee's `ensures` and must establish
//! its `requires`. Runtime checks are never removed, so a bug here can print a
//! wrong "proved" but cannot make a program unsafe.
//!
//! Modelled: 64-bit wrapping `int`, `bool`, slice/string *lengths*, struct
//! fields. Everything else (floats, element values, narrow ints, unknown calls)
//! is an arbitrary value, which can only lose proofs. Statements with no model
//! make the function "not analyzed", which is reported as a failure.

use crate::ast::*;
use crate::desugar::{as_contract, ensures_body};
use std::collections::{HashMap, HashSet};
use std::fmt::Write as _;
use std::io::Write as _;
use std::process::{Command, Stdio};

/// Values are SMT terms. `Any` is a value of unmodelled type.
#[derive(Clone, PartialEq, Debug)]
enum V {
    Int(String),
    Bool(String),
    Seq { len: String, elem: Option<TypeExpr> },
    Struct(String),
    Map,
    Any,
}

/// Symbolic state on one path. Keys are unique slots (`x#3`) and field paths
/// (`x#3.items`). A missing field path means "unknown", read lazily.
#[derive(Clone)]
struct State {
    pc: String,
    env: HashMap<String, V>,
}

#[derive(Default)]
struct Loop {
    label: Option<String>,
    breaks: Vec<State>,
    continues: Vec<State>,
}

struct Obligation {
    what: String,
    line: usize,
}

type R<T> = Result<T, String>;

struct Verifier<'a> {
    fns: &'a HashMap<String, &'a FnDef>,
    structs: &'a HashMap<String, &'a StructDef>,
    consts: &'a HashMap<String, i64>,
    /// Lowered wrapper carrying the contracts of the function being verified.
    contracts: &'a FnDef,
    out: String,
    obligations: Vec<Obligation>,
    scopes: Vec<HashMap<String, String>>,
    mutable: HashSet<String>,
    loops: Vec<Loop>,
    st: State,
    fresh: usize,
    line: usize,
    /// > 0 while evaluating a contract at a call site: its own bounds were
    /// already checked where it was declared.
    quiet: usize,
    /// Terms shown in counterexamples: `(source name, SMT term)`.
    shown: Vec<(String, String)>,
}

fn bv(n: i64) -> String {
    format!("(_ bv{} 64)", n as u64)
}

fn and(a: &str, b: &str) -> String {
    format!("(and {a} {b})")
}

fn in_bounds(i: &str, len: &str) -> String {
    format!("(and (bvsle {} {i}) (bvslt {i} {len}))", bv(0))
}

impl<'a> Verifier<'a> {
    // ---- SMT output ------------------------------------------------------

    fn id(&mut self) -> usize {
        self.fresh += 1;
        self.fresh
    }

    fn declare(&mut self, sort: &str) -> String {
        let n = format!("v{}", self.id());
        let _ = writeln!(self.out, "(declare-const {n} {sort})");
        n
    }

    fn define(&mut self, sort: &str, term: String) -> String {
        if !term.starts_with("(") || term.starts_with("(_") {
            return term;
        }
        let n = format!("v{}", self.id());
        let _ = writeln!(self.out, "(define-fun {n} () {sort} {term})");
        n
    }

    fn int(&mut self) -> V {
        V::Int(self.declare("(_ BitVec 64)"))
    }

    fn assume(&mut self, cond: &str) {
        let _ = writeln!(self.out, "(assert (=> {} {cond}))", self.st.pc);
    }

    /// Record a proof obligation on the current path.
    fn oblige(&mut self, goal: &str, what: String) {
        if self.quiet > 0 {
            return;
        }
        let k = self.obligations.len();
        let terms: String = self.shown.iter().map(|(_, t)| format!("{t} ")).collect();
        let _ = writeln!(
            self.out,
            "(push)\n(assert {})\n(assert (not {goal}))\n(echo \"@{k}\")\n(check-sat)\n{}(pop)",
            self.st.pc,
            if terms.is_empty() {
                String::new()
            } else {
                format!("(get-value ({terms}))\n")
            }
        );
        self.obligations.push(Obligation {
            what,
            line: self.line,
        });
    }

    /// Obligation backed by a runtime abort: it holds on every surviving path.
    fn check(&mut self, goal: &str, what: String) {
        self.oblige(goal, what);
        self.assume(goal);
    }

    // ---- Values ----------------------------------------------------------

    fn havoc(&mut self, ty: Option<&TypeExpr>) -> V {
        match ty {
            Some(TypeExpr::Named(n)) => match n.as_str() {
                "int" | "int64" => self.int(),
                "bool" => V::Bool(self.declare("Bool")),
                "string" => self.seq(None),
                s if self.structs.contains_key(s) => V::Struct(s.into()),
                _ => V::Any,
            },
            Some(TypeExpr::Array(e) | TypeExpr::RawArray(e)) => self.seq(Some((**e).clone())),
            Some(TypeExpr::Map(..)) => V::Map,
            Some(TypeExpr::Generic(n, _)) if n == "map" => V::Map,
            _ => V::Any,
        }
    }

    fn seq(&mut self, elem: Option<TypeExpr>) -> V {
        let len = self.declare("(_ BitVec 64)");
        // Physical limit: no allocation reaches 2^56 elements, so `len + 1`
        // cannot wrap.
        let _ = writeln!(
            self.out,
            "(assert (and (bvsle {} {len}) (bvsle {len} {})))",
            bv(0),
            bv(1 << 56)
        );
        V::Seq { len, elem }
    }

    fn havoc_like(&mut self, v: &V) -> V {
        match v {
            V::Int(_) => self.int(),
            V::Bool(_) => V::Bool(self.declare("Bool")),
            V::Seq { elem, .. } => self.seq(elem.clone()),
            other => other.clone(),
        }
    }

    fn as_int(&mut self, v: V) -> String {
        match v {
            V::Int(t) => t,
            _ => self.declare("(_ BitVec 64)"),
        }
    }

    fn as_bool(&mut self, v: V) -> String {
        match v {
            V::Bool(t) => t,
            _ => self.declare("Bool"),
        }
    }

    /// Fit a value into a declared type; a mismatch is an arbitrary value.
    fn coerce(&mut self, v: V, ty: Option<&TypeExpr>) -> V {
        if ty.is_none() {
            return v;
        }
        let want = self.havoc(ty);
        if std::mem::discriminant(&want) == std::mem::discriminant(&v) {
            v
        } else {
            want
        }
    }

    // ---- Environment -----------------------------------------------------

    fn slot(&self, name: &str) -> Option<String> {
        self.scopes.iter().rev().find_map(|s| s.get(name)).cloned()
    }

    fn forget_fields(&mut self, path: &str) {
        let prefix = format!("{path}.");
        self.st.env.retain(|k, _| !k.starts_with(&prefix));
    }

    /// Store `v` at `path`, with the known fields of the value.
    fn store(&mut self, path: &str, v: V, fields: Vec<(String, V)>) {
        self.forget_fields(path);
        self.st.env.insert(path.into(), v);
        for (f, v) in fields {
            self.st.env.insert(format!("{path}.{f}"), v);
        }
        // Name the unknown fields now: one first read inside a branch would be
        // forgotten when the branches join.
        self.fields_of(path);
    }

    fn bind(&mut self, name: &str, mutable: bool, v: V, fields: Vec<(String, V)>) -> String {
        let slot = format!("{name}#{}", self.id());
        self.scopes
            .last_mut()
            .expect("scope")
            .insert(name.into(), slot.clone());
        if mutable {
            self.mutable.insert(slot.clone());
        }
        self.store(&slot, v, fields);
        slot
    }

    /// Slot path of `x` or `x.f.g`.
    fn path(&self, e: &Expr) -> Option<String> {
        match e {
            Expr::Ident(n) => self.slot(n),
            Expr::Field { base, field } => Some(format!("{}.{field}", self.path(base)?)),
            _ => None,
        }
    }

    fn read_path(&mut self, path: &str) -> V {
        if let Some(v) = self.st.env.get(path) {
            return v.clone();
        }
        let Some((base, field)) = path.rsplit_once('.') else {
            return V::Any;
        };
        let ty = match self.read_path(base) {
            V::Struct(s) => self.structs[&s]
                .fields
                .iter()
                .find(|(n, ..)| n == field)
                .map(|(_, t, _)| t.clone()),
            _ => None,
        };
        let v = self.havoc(ty.as_ref());
        self.st.env.insert(path.into(), v.clone());
        v
    }

    /// Evaluate `e` with whatever is known about its fields.
    fn eval_fields(&mut self, e: &Expr) -> R<(V, Vec<(String, V)>)> {
        if let Expr::StructLit {
            name,
            fields,
            update: None,
        } = e
        {
            let mut known = Vec::new();
            for (f, e) in fields {
                let (v, sub) = self.eval_fields(e)?;
                let ty = self.structs.get(name).and_then(|s| {
                    s.fields
                        .iter()
                        .find(|(n, ..)| n == f)
                        .map(|(_, t, _)| t.clone())
                });
                let v = self.coerce(v, ty.as_ref());
                known.push((f.clone(), v));
                known.extend(sub.into_iter().map(|(p, v)| (format!("{f}.{p}"), v)));
            }
            let v = self.havoc(Some(&TypeExpr::Named(name.clone())));
            return Ok((v, known));
        }
        let v = self.eval(e)?;
        let known = match self.path(e) {
            Some(p) => self.fields_of(&p),
            None => vec![],
        };
        Ok((v, known))
    }

    /// Every field under `path`, read now so that two copies share the values.
    fn fields_of(&mut self, path: &str) -> Vec<(String, V)> {
        // Depth limit: recursive structs.
        let mut work = vec![(path.to_string(), 0)];
        while let Some((p, depth)) = work.pop() {
            if let V::Struct(s) = self.read_path(&p) {
                let structs = self.structs;
                for (f, ..) in &structs[&s].fields {
                    let fp = format!("{p}.{f}");
                    self.read_path(&fp);
                    if depth < 2 {
                        work.push((fp, depth + 1));
                    }
                }
            }
        }
        let prefix = format!("{path}.");
        self.st
            .env
            .iter()
            .filter_map(|(k, v)| Some((k.strip_prefix(&prefix)?.to_string(), v.clone())))
            .collect()
    }

    /// The callee may have written through this argument.
    fn clobber(&mut self, e: &Expr) {
        let Some(path) = self.path(e) else { return };
        let root = path.split('.').next().unwrap_or(&path);
        if self.mutable.contains(root) {
            let old = self.read_path(&path);
            let new = self.havoc_like(&old);
            self.store(&path, new, vec![]);
        }
    }

    // ---- Control flow ----------------------------------------------------

    fn dead(&self) -> bool {
        self.st.pc == "false"
    }

    fn under(&mut self, cond: &str) {
        self.st.pc = if cond == "true" {
            self.st.pc.clone()
        } else {
            let t = and(&self.st.pc, cond);
            self.define("Bool", t)
        };
    }

    /// Join paths with disjoint conditions.
    fn merge(&mut self, states: Vec<State>) {
        let mut live = states.into_iter().filter(|s| s.pc != "false");
        let Some(mut acc) = live.next() else {
            self.st.pc = "false".into();
            return;
        };
        for s in live {
            let mut env = HashMap::new();
            for (k, a) in acc.env {
                let Some(b) = s.env.get(&k) else { continue };
                let v = self.ite(&s.pc, b.clone(), a);
                env.insert(k, v);
            }
            let pc = format!("(or {} {})", acc.pc, s.pc);
            acc = State {
                pc: self.define("Bool", pc),
                env,
            };
        }
        self.st = acc;
    }

    fn ite(&mut self, c: &str, a: V, b: V) -> V {
        const BV: &str = "(_ BitVec 64)";
        if a == b {
            return a;
        }
        match (a, b) {
            (V::Int(a), V::Int(b)) => V::Int(self.define(BV, format!("(ite {c} {a} {b})"))),
            (V::Bool(a), V::Bool(b)) => V::Bool(self.define("Bool", format!("(ite {c} {a} {b})"))),
            (V::Seq { len: a, elem }, V::Seq { len: b, elem: e2 }) if elem == e2 => V::Seq {
                len: self.define(BV, format!("(ite {c} {a} {b})")),
                elem,
            },
            _ => V::Any,
        }
    }

    /// Run two alternatives and join them. Returns the joined value.
    fn branch(
        &mut self,
        cond: &str,
        yes: impl FnOnce(&mut Self) -> R<V>,
        no: impl FnOnce(&mut Self) -> R<V>,
    ) -> R<V> {
        let start = self.st.clone();
        self.under(cond);
        let a = yes(self)?;
        let left = std::mem::replace(&mut self.st, start);
        self.under(&format!("(not {cond})"));
        let b = no(self)?;
        let right = self.st.clone();
        let v = match (left.pc == "false", right.pc == "false") {
            (true, _) => b,
            (_, true) => a,
            _ => self.ite(&left.pc, a, b),
        };
        self.merge(vec![left, right]);
        Ok(v)
    }

    fn scoped<T>(&mut self, f: impl FnOnce(&mut Self) -> R<T>) -> R<T> {
        self.scopes.push(HashMap::new());
        let r = f(self);
        self.scopes.pop();
        r
    }

    /// Execute a block; its value is the trailing expression.
    fn block(&mut self, b: &Block) -> R<V> {
        self.scoped(|s| {
            let mut value = V::Any;
            for (i, stmt) in b.stmts.iter().enumerate() {
                if s.dead() {
                    break;
                }
                if b.line_of(i) > 0 {
                    s.line = b.line_of(i);
                }
                value = match stmt {
                    Stmt::Expr(e) => s.eval(e)?,
                    _ => {
                        s.stmt(stmt)?;
                        V::Any
                    }
                };
            }
            Ok(value)
        })
    }

    fn stmt(&mut self, stmt: &Stmt) -> R<()> {
        if let Some((kind, cond)) = as_contract(stmt) {
            // Invariants are consumed by `run_loop`, `ensures` by callers and
            // `ret`. Anything left is a check the programmer relies on.
            let v = self.eval(cond)?;
            let c = self.as_bool(v);
            self.check(&c, format!("{kind:?}").to_lowercase());
            return Ok(());
        }
        match stmt {
            // Writes through one alias would be visible through the other.
            Stmt::Let {
                ownership: Ownership::Share,
                ..
            } => return Err("`share`".into()),
            Stmt::Let {
                name,
                mutable,
                ty,
                init,
                ..
            } => {
                let (v, fields) = self.eval_fields(init)?;
                let v = self.coerce(v, ty.as_ref());
                self.bind(name, *mutable, v, fields);
            }
            Stmt::LetMulti {
                names,
                mutable,
                init,
            } => {
                self.eval(init)?;
                for n in names {
                    self.bind(n, *mutable, V::Any, vec![]);
                }
            }
            Stmt::LetCommaOk {
                value,
                ok,
                mutable,
                base,
                index,
            } => {
                self.eval(base)?;
                self.eval(index)?;
                self.bind(value, *mutable, V::Any, vec![]);
                let b = V::Bool(self.declare("Bool"));
                self.bind(ok, *mutable, b, vec![]);
            }
            Stmt::Assign { name, value } => {
                let (v, fields) = self.eval_fields(value)?;
                if let Some(slot) = self.slot(name) {
                    self.assign(&slot, v, fields);
                }
            }
            Stmt::FieldAssign { base, field, value } => {
                let (v, fields) = self.eval_fields(value)?;
                match self.path(base) {
                    Some(p) => self.assign(&format!("{p}.{field}"), v, fields),
                    // `a[i].f = v`: element contents are not modelled.
                    None => {
                        self.eval(base)?;
                    }
                }
            }
            Stmt::IndexAssign { base, index, value } => {
                self.eval(value)?;
                self.index(base, index)?;
            }
            Stmt::Expr(e) => {
                self.eval(e)?;
            }
            Stmt::Return(e) => {
                let (v, fields) = match e {
                    Some(e) => self.eval_fields(e)?,
                    None => (V::Any, vec![]),
                };
                self.ret(v, fields)?;
            }
            Stmt::If {
                init,
                cond,
                then_block,
                else_block,
            } => self.scoped(|s| {
                if let Some(i) = init {
                    s.stmt(i)?;
                }
                let v = s.eval(cond)?;
                let c = s.as_bool(v);
                s.branch(
                    &c,
                    |s| s.block(then_block),
                    |s| else_block.as_ref().map_or(Ok(V::Any), |b| s.block(b)),
                )?;
                Ok(())
            })?,
            Stmt::While { label, cond, body } => {
                self.run_loop(label, body, None, |s| s.eval(cond), |_| Ok(()))?
            }
            Stmt::CFor {
                label,
                init,
                cond,
                post,
                body,
            } => self.scoped(|s| {
                s.stmt(init)?;
                s.run_loop(label, body, None, |s| s.eval(cond), |s| s.stmt(post))
            })?,
            Stmt::For {
                label,
                binders,
                is_range,
                iter,
                body,
            } => {
                let it = self.eval(iter)?;
                if matches!(it, V::Struct(_)) {
                    return Err("custom iterator".into());
                }
                let (count, elem) = match &it {
                    V::Int(n) => (Some(n.clone()), None),
                    V::Seq { len, elem } => (Some(len.clone()), elem.clone()),
                    _ => (None, None),
                };
                let counts = matches!(it, V::Int(_));
                let vars = |s: &mut Self| {
                    let i = s.int();
                    if let (V::Int(t), Some(n)) = (&i, &count) {
                        let c = in_bounds(t, n);
                        s.assume(&c);
                    }
                    let index = if count.is_some() { i } else { V::Any };
                    let value = s.havoc(elem.as_ref());
                    let first = if *is_range || counts {
                        index
                    } else {
                        value.clone()
                    };
                    for (b, v) in binders.iter().zip([first, value]) {
                        s.bind(b, false, v, vec![]);
                    }
                    Ok(())
                };
                self.run_loop(
                    label,
                    body,
                    Some(&vars),
                    |s| Ok(V::Bool(s.declare("Bool"))),
                    |_| Ok(()),
                )?
            }
            Stmt::Break(label) | Stmt::Continue(label) => {
                let st = self.st.clone();
                let target = self
                    .loops
                    .iter_mut()
                    .rev()
                    .find(|l| label.is_none() || l.label == *label)
                    .ok_or("break outside loop")?;
                match stmt {
                    Stmt::Break(_) => target.breaks.push(st),
                    _ => target.continues.push(st),
                }
                self.st.pc = "false".into();
            }
            // Runtime bounds checks are off in here, so proofs matter most.
            Stmt::Unsafe { body } | Stmt::Arena { body, .. } => {
                self.block(body)?;
            }
            Stmt::IfLet { .. } => return Err("`if let`".into()),
            Stmt::Defer { .. } => return Err("`defer`".into()),
            Stmt::Crew { .. } => return Err("`crew`".into()),
            Stmt::Select { .. } => return Err("`select`".into()),
        }
        Ok(())
    }

    fn assign(&mut self, path: &str, v: V, fields: Vec<(String, V)>) {
        // Keep the variable's own type: an arbitrary value of it if the new
        // one is not modelled.
        let old = self.read_path(path);
        let v = if std::mem::discriminant(&old) == std::mem::discriminant(&v) {
            v
        } else {
            self.havoc_like(&old)
        };
        self.store(path, v, fields);
    }

    /// `vars` binds per-iteration variables of a `for`.
    ///
    /// Variables the body changes are found by running it: forget whatever
    /// differs after an iteration and repeat until nothing new changes. The
    /// final run starts from a state that covers every iteration.
    fn run_loop(
        &mut self,
        label: &Option<String>,
        body: &Block,
        vars: Option<&dyn Fn(&mut Self) -> R<()>>,
        cond: impl Fn(&mut Self) -> R<V>,
        post: impl Fn(&mut Self) -> R<()>,
    ) -> R<()> {
        let n = body
            .stmts
            .iter()
            .take_while(|s| matches!(as_contract(s), Some((ContractKind::Invariant, _))))
            .count();
        let invariants: Vec<(&Expr, usize)> = (0..n)
            .filter_map(|i| Some((as_contract(&body.stmts[i])?.1, body.line_of(i))))
            .collect();
        let rest = Block {
            stmts: body.stmts[n..].to_vec(),
            source_lines: body.source_lines.get(n..).unwrap_or(&[]).into(),
        };
        let line = self.line;
        // For `for` loops an invariant may mention the loop variables, so it is
        // only meaningful inside an iteration.
        let hold = |s: &mut Self, when: &str, prove: bool| -> R<()> {
            for (e, line) in &invariants {
                s.line = *line;
                let v = s.eval(e)?;
                let c = s.as_bool(v);
                if prove {
                    s.oblige(&c, format!("invariant {when}"));
                }
                s.assume(&c);
            }
            Ok(())
        };
        if vars.is_some() && !invariants.is_empty() {
            return Err("`invariant` on a `for ... in` loop (use `while`)".into());
        }
        hold(self, "holds on entry", true)?;

        let entry = self.st.clone();
        let mut changed: HashSet<String> = HashSet::new();
        loop {
            let mark = (self.out.len(), self.obligations.len());
            let outer: Vec<_> = self
                .loops
                .iter()
                .map(|l| (l.breaks.len(), l.continues.len()))
                .collect();
            self.st = entry.clone();
            for k in &changed {
                if let Some(v) = entry.env.get(k) {
                    let v = self.havoc_like(v);
                    self.st.env.insert(k.clone(), v);
                }
            }
            hold(self, "", false)?;
            let head = self.st.clone();

            self.loops.push(Loop {
                label: label.clone(),
                ..Loop::default()
            });
            self.line = line;
            let exit = self.scoped(|s| {
                let v = cond(s)?;
                let c = s.as_bool(v);
                let mut exit = s.st.clone();
                s.under(&c);
                if let Some(vars) = vars {
                    vars(s)?;
                }
                s.block(&rest)?;
                std::mem::swap(&mut s.st, &mut exit);
                let not = format!("(not {c})");
                s.under(&not);
                std::mem::swap(&mut s.st, &mut exit);
                Ok(exit)
            })?;
            let frame = self.loops.pop().expect("loop frame");
            let mut ends = frame.continues;
            ends.push(self.st.clone());
            self.merge(ends);
            if !self.dead() {
                post(self)?;
                hold(self, "is preserved", true)?;
            }

            let before = changed.len();
            if !self.dead() {
                for (k, v) in &head.env {
                    if self.st.env.get(k) != Some(v) {
                        changed.insert(k.clone());
                    }
                }
            }
            if changed.len() == before {
                let mut exits = frame.breaks;
                exits.push(exit);
                self.merge(exits);
                self.line = line;
                return Ok(());
            }
            // Discard the trial run.
            self.out.truncate(mark.0);
            self.obligations.truncate(mark.1);
            for (l, (b, c)) in self.loops.iter_mut().zip(outer) {
                l.breaks.truncate(b);
                l.continues.truncate(c);
            }
        }
    }

    /// Leave the function: its `ensures` must hold.
    fn ret(&mut self, v: V, fields: Vec<(String, V)>) -> R<()> {
        let f = self.contracts;
        let v = self.coerce(v, f.ret.as_ref());
        // Contracts see the parameters, not the locals that shadow them.
        let inner = self.scopes.split_off(1);
        let line = self.line;
        let params = self.scopes[0].clone();
        self.scopes.push(HashMap::new());
        for p in f.params.iter().filter(|p| p.mutable && p.name != "self") {
            // By value or by reference depending on type: assume neither.
            let old = self.read_path(&params[&p.name]);
            let new = self.havoc_like(&old);
            self.bind(&p.name, false, new, vec![]);
        }
        self.bind("result", false, v, fields);
        for (e, l) in contracts_of(f, ContractKind::Ensures) {
            let v = self.eval(e)?;
            let c = self.as_bool(v);
            self.line = line;
            self.oblige(&c, format!("ensures (line {l}) at this return"));
        }
        self.scopes.truncate(1);
        self.scopes.extend(inner);
        self.st.pc = "false".into();
        Ok(())
    }

    // ---- Expressions -----------------------------------------------------

    fn index(&mut self, base: &Expr, index: &Expr) -> R<V> {
        let b = self.eval(base)?;
        let i = self.eval(index)?;
        let i = self.as_int(i);
        Ok(match b {
            V::Seq { len, elem } => {
                self.check(&in_bounds(&i, &len), "index in bounds".into());
                self.havoc(elem.as_ref())
            }
            V::Map => V::Any,
            _ => {
                self.oblige("false", "index in bounds (length not modelled)".into());
                V::Any
            }
        })
    }

    fn eval(&mut self, e: &Expr) -> R<V> {
        Ok(match e {
            Expr::Int(n) => V::Int(bv(*n)),
            Expr::Bool(b) => V::Bool(b.to_string()),
            Expr::Float(_) => V::Any,
            Expr::String(s) => V::Seq {
                len: bv(s.len() as i64),
                elem: None,
            },
            Expr::Ident(n) => match (self.slot(n), self.consts.get(n)) {
                (Some(slot), _) => self.read_path(&slot),
                (None, Some(c)) => V::Int(bv(*c)),
                _ => V::Any,
            },
            Expr::Field { base, .. } => match self.path(e) {
                Some(p) => self.read_path(&p),
                None => {
                    self.eval(base)?;
                    V::Any
                }
            },
            Expr::Unary { op, expr } => {
                let v = self.eval(expr)?;
                match (op, v) {
                    (UnaryOp::Not, v) => {
                        let b = self.as_bool(v);
                        V::Bool(format!("(not {b})"))
                    }
                    (UnaryOp::Neg, V::Int(t)) => V::Int(format!("(bvneg {t})")),
                    (UnaryOp::BitNot, V::Int(t)) => V::Int(format!("(bvnot {t})")),
                    _ => V::Any,
                }
            }
            Expr::Binary { op, left, right } => self.binary(*op, left, right)?,
            Expr::Index { base, index } => self.index(base, index)?,
            Expr::Slice {
                base,
                low,
                high,
                max,
            } => {
                let b = self.eval(base)?;
                let mut ends = [None, None, None];
                for (slot, e) in ends.iter_mut().zip([low, high, max]) {
                    if let Some(e) = e {
                        let v = self.eval(e)?;
                        *slot = Some(self.as_int(v));
                    }
                }
                let V::Seq { len, elem } = b else {
                    self.oblige("false", "slice in bounds (length not modelled)".into());
                    return Ok(V::Any);
                };
                let [lo, hi, _] = ends;
                let (lo, hi) = (lo.unwrap_or_else(|| bv(0)), hi.unwrap_or_else(|| len.clone()));
                let ok = format!(
                    "(and (bvsle {} {lo}) (bvsle {lo} {hi}) (bvsle {hi} {len}))",
                    bv(0)
                );
                self.oblige(&ok, "slice in bounds".into());
                // The runtime clamps instead of aborting, so the length is only
                // known when the range was valid.
                let out = self.seq(elem);
                if let V::Seq { len: n, .. } = &out {
                    self.assume(&format!("(=> {ok} (= {n} (bvsub {hi} {lo})))"));
                }
                out
            }
            Expr::Array(items) => {
                for i in items {
                    self.eval(i)?;
                }
                let elem = match items.first() {
                    Some(Expr::Int(_)) => Some(TypeExpr::Named("int".into())),
                    _ => None,
                };
                V::Seq {
                    len: bv(items.len() as i64),
                    elem,
                }
            }
            Expr::Tuple(items) => {
                for i in items {
                    self.eval(i)?;
                }
                V::Any
            }
            Expr::StructLit { fields, update, .. } => {
                if let Some(u) = update {
                    self.eval(u)?;
                }
                for (_, e) in fields {
                    self.eval(e)?;
                }
                self.struct_value(e)
            }
            Expr::StructLitPos { values, .. } => {
                for v in values {
                    self.eval(v)?;
                }
                self.struct_value(e)
            }
            Expr::StringInterp(parts) => {
                for p in parts {
                    if let InterpPart::Expr(e, _) = p {
                        self.eval(e)?;
                    }
                }
                self.seq(None)
            }
            Expr::Convert { ty, args } => {
                for a in args {
                    self.eval(a)?;
                }
                self.havoc(Some(ty))
            }
            Expr::Make { ty, len, cap } => {
                let n = match len {
                    Some(e) => {
                        let v = self.eval(e)?;
                        Some(self.as_int(v))
                    }
                    None => None,
                };
                if let Some(c) = cap {
                    self.eval(c)?;
                }
                let v = self.havoc(Some(ty));
                if let (V::Seq { len, .. }, Some(n)) = (&v, n) {
                    // Negative lengths abort on one backend and clamp on another.
                    self.assume(&format!("(=> (bvsle {} {n}) (= {len} {n}))", bv(0)));
                }
                v
            }
            Expr::IfExpr {
                cond,
                then_block,
                else_block,
            } => {
                let v = self.eval(cond)?;
                let c = self.as_bool(v);
                self.branch(&c, |s| s.block(then_block), |s| s.block(else_block))?
            }
            Expr::Block(b) => self.block(b)?,
            Expr::Match { scrutinee, arms } => {
                self.eval(scrutinee)?;
                // Which arm runs is not modelled: any of them may.
                let start = self.st.clone();
                let mut ends = Vec::new();
                for arm in arms {
                    self.st = start.clone();
                    let pick = self.declare("Bool");
                    // Keep arm conditions disjoint for `merge`.
                    let mut c = pick.clone();
                    for (_, prev) in &ends {
                        c = format!("(and {c} (not {prev}))");
                    }
                    self.under(&c);
                    self.scoped(|s| {
                        s.bind_pattern(&arm.pattern);
                        if let Some(g) = &arm.guard {
                            let v = s.eval(g)?;
                            let g = s.as_bool(v);
                            s.under(&g);
                        }
                        s.eval(&arm.body)
                    })?;
                    ends.push((self.st.clone(), pick));
                }
                self.merge(ends.into_iter().map(|(s, _)| s).collect());
                V::Any
            }
            Expr::Try(inner) => {
                self.eval(inner)?;
                let failed = self.declare("Bool");
                self.branch(
                    &failed,
                    |s| {
                        s.ret(V::Any, vec![])?;
                        Ok(V::Any)
                    },
                    |_| Ok(V::Any),
                )?
            }
            Expr::Call { callee, args } => match callee.as_ref() {
                Expr::Ident(name) => self.call(name, args)?,
                _ => {
                    self.eval(callee)?;
                    self.opaque_call(args)?
                }
            },
            Expr::Method {
                receiver,
                method,
                args,
            } => {
                let recv = self.eval(receiver)?;
                let mut target = match &recv {
                    V::Struct(s) => Some(format!("{s}_{method}")),
                    _ => None,
                };
                if let Expr::Ident(pkg) = receiver.as_ref() {
                    if self.slot(pkg).is_none() {
                        let name = format!("{pkg}__{method}");
                        if self.fns.contains_key(&name) {
                            return self.call(&name, args);
                        }
                    }
                }
                target = target.filter(|t| self.fns.contains_key(t));
                if let Some(t) = target {
                    let mut all = vec![(**receiver).clone()];
                    all.extend(args.iter().cloned());
                    return self.call(&t, &all);
                }
                let suffix = format!("_{method}");
                if self.fns.iter().any(|(n, f)| {
                    n.ends_with(&suffix) && !contracts_of(f, ContractKind::Requires).is_empty()
                }) {
                    self.oblige("false", format!("requires of `{method}` (receiver type unknown)"));
                }
                self.clobber(receiver);
                self.opaque_call(args)?
            }
            Expr::Lambda { .. } => return Err("closures".into()),
            Expr::ChanOpen { .. } => V::Any,
            Expr::Kick { .. } | Expr::Join(_) | Expr::Fan { .. } => {
                return Err("concurrency".into())
            }
        })
    }

    fn struct_value(&mut self, e: &Expr) -> V {
        match e {
            Expr::StructLit { name, .. } | Expr::StructLitPos { name, .. } => {
                self.havoc(Some(&TypeExpr::Named(name.clone())))
            }
            _ => V::Any,
        }
    }

    fn bind_pattern(&mut self, p: &Pattern) {
        match p {
            Pattern::Ident(n) => {
                self.bind(n, false, V::Any, vec![]);
            }
            Pattern::Variant { bindings: ps, .. } | Pattern::Or(ps) | Pattern::Tuple(ps) => {
                ps.iter().for_each(|p| self.bind_pattern(p))
            }
            Pattern::Struct { fields, .. } => fields.iter().for_each(|(_, p)| self.bind_pattern(p)),
            Pattern::Wildcard | Pattern::Literal(_) => {}
        }
    }

    fn binary(&mut self, op: BinOp, left: &Expr, right: &Expr) -> R<V> {
        let l = self.eval(left)?;
        if matches!(op, BinOp::And | BinOp::Or) {
            let a = self.as_bool(l);
            let rhs = |s: &mut Self| s.eval(right).map(|v| V::Bool(s.as_bool(v)));
            // The right side only runs (and is only checked) when it is reached.
            return if op == BinOp::And {
                self.branch(&a, rhs, |_| Ok(V::Bool("false".into())))
            } else {
                self.branch(&a, |_| Ok(V::Bool("true".into())), rhs)
            };
        }
        let r = self.eval(right)?;
        let cmp = matches!(
            op,
            BinOp::Eq | BinOp::Ne | BinOp::Lt | BinOp::Le | BinOp::Gt | BinOp::Ge
        );
        Ok(match (l, r) {
            (V::Int(a), V::Int(b)) => {
                let f = match op {
                    BinOp::Add => "bvadd",
                    BinOp::Sub => "bvsub",
                    BinOp::Mul => "bvmul",
                    BinOp::Div | BinOp::Mod => {
                        let nz = format!("(not (= {b} {}))", bv(0));
                        self.check(&nz, "divisor is not zero".into());
                        if op == BinOp::Div {
                            "bvsdiv"
                        } else {
                            "bvsrem"
                        }
                    }
                    BinOp::BitAnd => "bvand",
                    BinOp::BitOr => "bvor",
                    BinOp::BitXor => "bvxor",
                    BinOp::Eq => "=",
                    BinOp::Ne => "distinct",
                    BinOp::Lt => "bvslt",
                    BinOp::Le => "bvsle",
                    BinOp::Gt => "bvsgt",
                    BinOp::Ge => "bvsge",
                    // Shift counts >= 64 are target-dependent.
                    _ => return Ok(self.int()),
                };
                let t = format!("({f} {a} {b})");
                if cmp {
                    V::Bool(self.define("Bool", t))
                } else {
                    V::Int(self.define("(_ BitVec 64)", t))
                }
            }
            (V::Bool(a), V::Bool(b)) if op == BinOp::Eq => V::Bool(format!("(= {a} {b})")),
            (V::Bool(a), V::Bool(b)) if op == BinOp::Ne => V::Bool(format!("(distinct {a} {b})")),
            (V::Seq { len: a, elem: None }, V::Seq { len: b, elem: None }) if op == BinOp::Add => {
                let v = self.seq(None);
                if let V::Seq { len, .. } = &v {
                    self.assume(&format!("(= {len} (bvadd {a} {b}))"));
                }
                v
            }
            _ if cmp => V::Bool(self.declare("Bool")),
            _ => {
                if matches!(op, BinOp::Div | BinOp::Mod) && !is_float(left) && !is_float(right) {
                    self.oblige("false", "divisor is not zero (type not modelled)".into());
                }
                V::Any
            }
        })
    }

    fn opaque_call(&mut self, args: &[Expr]) -> R<V> {
        for a in args {
            self.eval(a)?;
        }
        for a in args {
            self.clobber(a);
        }
        Ok(V::Any)
    }

    fn call(&mut self, name: &str, args: &[Expr]) -> R<V> {
        if self.slot(name).is_some() {
            return self.opaque_call(args);
        }
        let fns = self.fns;
        let Some(f) = fns.get(name).copied() else {
            return self.builtin(name, args);
        };
        let mut vals = Vec::new();
        for a in args {
            vals.push(self.eval_fields(a)?);
        }
        let requires = contracts_of(f, ContractKind::Requires);
        let ensures = contracts_of(f, ContractKind::Ensures);
        if (!requires.is_empty() || !ensures.is_empty()) && f.params.len() != args.len() {
            return Err(format!("call to `{name}` with variadic or default arguments"));
        }
        // Contracts only see the callee's parameters.
        let caller = std::mem::replace(&mut self.scopes, vec![HashMap::new()]);
        self.quiet += 1;
        for (p, (v, fields)) in f.params.iter().zip(vals) {
            // Passing `int` to a narrower parameter changes its value.
            let v = self.coerce(v, Some(&p.ty));
            self.bind(&p.name, false, v, fields);
        }
        for (e, _) in requires {
            let v = self.eval(e)?;
            let c = self.as_bool(v);
            self.quiet -= 1;
            self.check(&c, format!("requires of `{name}`"));
            self.quiet += 1;
        }

        let callee = std::mem::replace(&mut self.scopes, caller);
        for (p, a) in f.params.iter().zip(args) {
            if p.mutable {
                self.clobber(a);
            }
        }
        let mut after = Vec::new();
        for (p, a) in f.params.iter().zip(args).filter(|(p, _)| p.mutable) {
            let v = match self.path(a) {
                Some(path) if p.name == "self" => (self.read_path(&path), self.fields_of(&path)),
                _ => {
                    let old = self.eval(a)?;
                    (self.havoc_like(&old), vec![])
                }
            };
            after.push((p.name.clone(), v));
        }
        let caller = std::mem::replace(&mut self.scopes, callee);
        for (n, (v, fields)) in after {
            self.bind(&n, false, v, fields);
        }
        let result = self.havoc(f.ret.as_ref());
        self.bind("result", false, result.clone(), vec![]);
        for (e, _) in ensures {
            let v = self.eval(e)?;
            let c = self.as_bool(v);
            self.assume(&c);
        }
        self.quiet -= 1;
        self.scopes = caller;
        Ok(result)
    }

    fn builtin(&mut self, name: &str, args: &[Expr]) -> R<V> {
        match (name, args) {
            ("len" | "str_len", [a]) => {
                return Ok(match self.eval(a)? {
                    V::Seq { len, .. } => V::Int(len),
                    _ => match self.seq(None) {
                        V::Seq { len, .. } => V::Int(len),
                        _ => V::Any,
                    },
                })
            }
            ("append", [a, item]) => {
                let base = self.eval(a)?;
                self.eval(item)?;
                let V::Seq { len, elem } = base else {
                    return Ok(V::Any);
                };
                let v = self.seq(elem);
                if let V::Seq { len: n, .. } = &v {
                    self.assume(&format!("(= {n} (bvadd {len} {}))", bv(1)));
                }
                return Ok(v);
            }
            ("int", [a]) => {
                return Ok(match self.eval(a)? {
                    V::Int(t) => V::Int(t),
                    _ => self.int(),
                })
            }
            ("assert", [a]) => {
                let v = self.eval(a)?;
                let c = self.as_bool(v);
                self.check(&c, "assert".into());
                return Ok(V::Any);
            }
            ("exit", [a]) => {
                self.eval(a)?;
                self.st.pc = "false".into();
                return Ok(V::Any);
            }
            // Read-only: arguments keep what is known about them.
            ("print" | "print_int" | "println" | "eprintln" | "eprint" | "string" | "cap", _) => {
                for a in args {
                    self.eval(a)?;
                }
                return Ok(V::Any);
            }
            _ => {}
        }
        self.opaque_call(args)
    }

    fn run(&mut self, body: &Block, assume_requires: bool) -> R<()> {
        let f = self.contracts;
        self.line = body.line_of(0);
        for p in &f.params {
            let v = if p.variadic {
                self.seq(None)
            } else {
                self.havoc(Some(&p.ty))
            };
            match &v {
                V::Int(t) | V::Bool(t) => self.shown.push((p.name.clone(), t.clone())),
                V::Seq { len, .. } => self.shown.push((format!("len({})", p.name), len.clone())),
                _ => {}
            }
            self.bind(&p.name, p.mutable, v, vec![]);
        }
        let requires = contracts_of(f, ContractKind::Requires);
        for (e, line) in &requires {
            self.line = *line;
            let v = self.eval(e)?;
            let c = self.as_bool(v);
            self.assume(&c);
        }
        if !requires.is_empty() {
            // Contradictory preconditions would make everything below "proved".
            let _ = writeln!(self.out, "(echo \"@pre\")\n(check-sat)");
        }
        let skip = if assume_requires { requires.len() } else { 0 };
        let stmts = &body.stmts[skip..];
        let lines = body.source_lines.get(skip..).unwrap_or(&[]);
        let returns = f.ret.is_some();
        self.scopes.push(HashMap::new());
        for (i, s) in stmts.iter().enumerate() {
            if self.dead() {
                break;
            }
            self.line = lines.get(i).copied().filter(|l| *l > 0).unwrap_or(self.line);
            match s {
                Stmt::Expr(e) if returns && i + 1 == stmts.len() => {
                    let (v, fields) = self.eval_fields(e)?;
                    self.ret(v, fields)?;
                }
                _ => self.stmt(s)?,
            }
        }
        if !self.dead() {
            self.ret(V::Any, vec![])?;
        }
        Ok(())
    }
}

fn is_float(e: &Expr) -> bool {
    matches!(e, Expr::Float(_))
}

/// Contracts of `kind` at the top level of a lowered function, with lines.
/// Only leading checks count as `requires`.
fn contracts_of(f: &FnDef, kind: ContractKind) -> Vec<(&Expr, usize)> {
    let leading = kind == ContractKind::Requires;
    f.body
        .stmts
        .iter()
        .enumerate()
        .take_while(|(_, s)| !leading || as_contract(s).is_some_and(|(k, _)| k == kind))
        .filter_map(|(i, s)| as_contract(s).map(|(k, e)| (k, e, f.body.line_of(i))))
        .filter(|(k, ..)| *k == kind)
        .map(|(_, e, l)| (e, l))
        .collect()
}

/// z3's answers by tag: `(verdict, model text)`.
fn solve(script: &str) -> R<HashMap<String, (String, String)>> {
    let mut child = Command::new("z3")
        .args(["-in", "-t:5000"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .map_err(|e| {
            format!("`mako prove` needs the z3 solver on PATH ({e}); install it with `brew install z3` or `apt install z3`")
        })?;
    let mut stdin = child.stdin.take().ok_or("z3 stdin")?;
    let text = script.to_string();
    let writer = std::thread::spawn(move || stdin.write_all(text.as_bytes()));
    let out = child.wait_with_output().map_err(|e| e.to_string())?;
    let _ = writer.join();
    let out = String::from_utf8_lossy(&out.stdout).into_owned();
    let mut answers = HashMap::new();
    for part in out.split('@').skip(1) {
        let mut lines = part.lines();
        let tag = lines.next().unwrap_or("").trim().to_string();
        let verdict = lines.next().unwrap_or("").trim().to_string();
        answers.insert(tag, (verdict, lines.collect::<Vec<_>>().join(" ")));
    }
    Ok(answers)
}

/// `n = -5, len(a) = 0` from z3's `((v1 #x..) (v2 true))`.
fn counterexample(shown: &[(String, String)], model: &str) -> String {
    let words: Vec<&str> = model
        .split(|c: char| c.is_whitespace() || c == '(' || c == ')')
        .collect();
    let mut parts = Vec::new();
    for (name, term) in shown {
        let Some(raw) = words
            .iter()
            .position(|w| w == term)
            .and_then(|i| words.get(i + 1))
        else {
            continue;
        };
        let val = match raw.strip_prefix("#x").map(|h| u64::from_str_radix(h, 16)) {
            Some(Ok(n)) => (n as i64).to_string(),
            _ => raw.to_string(),
        };
        parts.push(format!("{name} = {val}"));
    }
    parts.join(", ")
}

/// Verify every function of the entry file. Returns the report and whether
/// everything was proved.
pub fn prove(path: &str, program: &Program) -> R<(String, bool)> {
    let mut fns = HashMap::new();
    let mut structs = HashMap::new();
    let mut consts = HashMap::new();
    for item in &program.items {
        match item {
            Item::Fn(f) => {
                fns.insert(f.name.clone(), f);
            }
            Item::Struct(s) => {
                structs.insert(s.name.clone(), s);
            }
            Item::Const(c) => {
                if let Expr::Int(n) = c.value {
                    consts.insert(c.name.clone(), n);
                }
            }
            _ => {}
        }
    }
    // Original bodies of functions with `ensures`, by wrapper name.
    let mut bodies = HashMap::new();
    for f in fns.values() {
        if !contracts_of(f, ContractKind::Ensures).is_empty() {
            let (recv, short) = ensures_body(f);
            let inner = recv.map_or(short.clone(), |t| format!("{t}_{short}"));
            if let Some(b) = fns.get(&inner) {
                bodies.insert(f.name.clone(), *b);
            }
        }
    }
    let inner: HashSet<&str> = bodies.values().map(|f| f.name.as_str()).collect();

    let mut report = String::new();
    let (mut proved, mut failed) = (0, 0);
    for item in &program.items {
        let Item::Fn(f) = item else { continue };
        if f.source_file.is_some() || inner.contains(f.name.as_str()) {
            continue;
        }
        let body = bodies.get(&f.name).map_or(&f.body, |b| &b.body);
        let mut v = Verifier {
            fns: &fns,
            structs: &structs,
            consts: &consts,
            contracts: f,
            out: String::new(),
            obligations: vec![],
            scopes: vec![HashMap::new()],
            mutable: HashSet::new(),
            loops: vec![],
            st: State {
                pc: "true".into(),
                env: HashMap::new(),
            },
            fresh: 0,
            line: 0,
            quiet: 0,
            shown: vec![],
        };
        if let Err(why) = v.run(body, !bodies.contains_key(&f.name)) {
            failed += 1;
            let _ = writeln!(
                report,
                "{path}:{}: `{}` not analyzed: {why} not supported",
                v.line, f.name
            );
            continue;
        }
        if v.obligations.is_empty() {
            continue;
        }
        let answers = solve(&v.out)?;
        if answers.get("pre").is_some_and(|(a, _)| a == "unsat") {
            failed += 1;
            let _ = writeln!(
                report,
                "{path}: `{}`: `requires` can never be true, so nothing is proved",
                f.name
            );
            continue;
        }
        for (k, o) in v.obligations.iter().enumerate() {
            let (verdict, model) = answers.get(&k.to_string()).cloned().unwrap_or_default();
            if verdict == "unsat" {
                proved += 1;
                continue;
            }
            failed += 1;
            let _ = write!(report, "{path}:{}: `{}`: cannot prove {}", o.line, f.name, o.what);
            let ce = counterexample(&v.shown, &model);
            let _ = match verdict.as_str() {
                "sat" if ce.is_empty() => writeln!(report),
                "sat" => writeln!(report, " (e.g. {ce})"),
                "unknown" => writeln!(report, " (solver gave up)"),
                other => writeln!(report, " (solver error: {other})"),
            };
        }
    }
    let _ = writeln!(report, "{proved} proved, {failed} not proved");
    Ok((report, failed == 0))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::BTreeSet;
    use std::path::Path;

    fn run(file: &str) -> Option<(String, String, bool)> {
        if Command::new("z3").arg("--version").output().is_err() {
            eprintln!("skipped: z3 not installed");
            return None;
        }
        let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/verify").join(file);
        let src = std::fs::read_to_string(&path).unwrap();
        let program = crate::tooling::check_file(&path).unwrap();
        let (report, ok) = prove("f", &program).unwrap();
        Some((src, report, ok))
    }

    #[test]
    fn proves_correct_code() {
        let Some((_, report, ok)) = run("proved.mko") else { return };
        assert!(ok, "{report}");
    }

    /// Soundness: a missing line here is a false "proved".
    #[test]
    fn rejects_exactly_the_marked_lines() {
        let Some((src, report, _)) = run("rejected.mko") else { return };
        let want: BTreeSet<usize> = (1..)
            .zip(src.lines())
            .filter(|(_, l)| l.contains("REJECT") && !l.starts_with("//"))
            .map(|(n, _)| n)
            .collect();
        let got: BTreeSet<usize> = report
            .lines()
            .filter_map(|l| l.strip_prefix("f:")?.split(':').next()?.parse().ok())
            .collect();
        assert_eq!(want, got, "{report}");
    }
}
