---
name: raven-causal-inference-and-pearl-logic
description: Modelos Causales Estructurales (SCM) de Judea Pearl, Backdoor Criterion, do-calculus y resolucion de la Paradoja de Simpson.
---

# Raven Causal Inference & Pearl Logic

## Ajuste de Puerta Trasera (Backdoor Criterion)
$$P(Y = y \mid \text{do}(X = x)) = \sum_{z \in Z} P(Y = y \mid X = x, Z = z)\, P(Z = z)$$
