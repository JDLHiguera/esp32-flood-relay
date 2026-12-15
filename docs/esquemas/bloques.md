# Diagrama de bloques

Qué hace cada bloque y por dónde pasa la señal, de la sonda al agua que baja.
Para el cableado pin a pin, ve al [esquema de cableado](cableado.svg).

```mermaid
flowchart LR
  subgraph AGUA["El agua"]
    SUELO["Agua en el suelo"] --> SONDA["Sonda capacitiva<br/>DFRobot · 3 hilos"]
    BOMBA["Bomba de agua<br/>(taladro)"] --> ACHICA["Baja el nivel de agua"]
    ACHICA --> SUELO
  end

  subgraph BT["Baja tensión · 3,3 V y 5 V"]
    ADC["ADC1 del ESP32<br/>D34 (GPIO34) · 0,14 V mojado / 2,26 V seco"]
    CTRL["Máquina de estados<br/>histéresis, mínimos, tandas, ciclos"]
    RELEC["Bobinas del HL-52S<br/>D26 (canal 1) · D25 (canal 2, opcional)<br/>activo a nivel bajo"]
    FUENTE["Alimentación<br/>USB → VIN 5 V → regulador 3,3 V"]
    ADC -->|"µV a mV, 10 lecturas/s"| CTRL
    CTRL -->|"LOW = bobina excitada"| RELEC
    FUENTE --> ADC
    FUENTE --> CTRL
    FUENTE --> RELEC
  end

  subgraph RED["Red · 230 V ~"]
    CONTACTOS["Contactos COM-NO<br/>del relé HL-52S"]
    FUSIBLE["Fusible 5 A<br/>(pendiente)"]
    SNUBBER["Snubber RC<br/>(pendiente)"]
    TOMA["Enchufe 230 V<br/>+ diferencial (RCD)"]
    CONTACTOS --> BOMBA
    FUSIBLE --- CONTACTOS
    SNUBBER -.-> CONTACTOS
    TOMA --> FUSIBLE
  end

  subgraph UI["Interfaz y consola"]
    WEB["Página web en el propio equipo<br/>FloodRelay-XXXX · http://192.168.4.1"]
    SERIE["Consola serie<br/>115200 baudios"]
  end

  SONDA -->|"amarillo: señal analógica"| ADC
  RELEC -->|"optoacoplador:<br/>sin contacto eléctrico"| CONTACTOS
  CTRL -.->|"estado + parámetros"| WEB
  WEB -.->|"órdenes: modo, umbrales, calibración"| CTRL
  CTRL -.-> SERIE
```

## Lo que hay que leer de este dibujo

- **La señal va en un solo sentido**: sonda → ADC → control → relé → contactos →
  bomba. El lazo se cierra en el mundo físico (la bomba baja el agua y la sonda lo
  nota), no en el software.
- **El único puente entre los dos mundos es el optoacoplador del relé.** El ESP32
  nunca "ve" 230 V: solo enciende un LED dentro del módulo. Por eso el módulo es
  optoacoplado y por eso el cableado de los dos lados no debe tocarse por ningún
  otro sitio.
- **La interfaz web cuelga del control, no al revés.** Si el móvil se cae o no hay
  nadie conectado, la bomba sigue funcionando igual: el lazo de control corre en su
  propia tarea y nunca espera a la red.
- **La alimentación es una sola**: el USB da 5 V, y de ahí salen los 3,3 V para el
  ESP32 y para la sonda, y los 5 V para la bobina del relé. Si el taladro hace
  caer la tensión al arrancar, se nota aquí (ver
  [montaje.md](../montaje.md#si-se-reinicia-al-arrancar-la-bomba)).
