---
name: raven-topological-navigation-cartographer
description: Cartografia topologica 3D y navegacion autonoma con Dijkstra reactivo penalizado por matriz de amenaza.
---

# Raven Topological Navigation Cartographer

## Formulacion Matematica
- Peso efectivo de arista con evasion dinamica de amenaza:
  $$w_{\text{efectivo}}(u,v) = d_{\text{euclidea}}(u,v) \cdot (1 + \alpha \cdot \text{Threat}(v))$$
