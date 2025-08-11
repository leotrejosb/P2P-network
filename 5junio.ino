#include <WiFi.h>
#include <esp_now.h>
#include <vector>

#define MAX_NODOS 20
#define MAX_MSGS 50

String nodosAgregados[MAX_NODOS];
String nombresNodos[MAX_NODOS];
int cantidadNodos = 0;
String msgIDsRecibidos[MAX_MSGS];
int cantidadMsgs = 0;
String localMac;
String localID = "NodoA";
bool menuActivo = false;
bool recepcionActiva = true;

void limpiarPantalla() {
  for (int i = 0; i < 30; i++) Serial.println();
}

void mostrarListaNodos() {
  Serial.println("\n  Nodos conocidos:");
  for (int i = 0; i < cantidadNodos; i++) {
    Serial.print(String(i + 1)); Serial.print(". ");
    Serial.print(nombresNodos[i]); Serial.print(" (");
    Serial.print(nodosAgregados[i]); Serial.println(")");
  }
}

bool nodoYaAgregado(String mac) {
  for (int i = 0; i < cantidadNodos; i++) {
    if (nodosAgregados[i] == mac) return true;
  }
  return false;
}

void agregarNodo(String mac, String nombre) {
  if (!nodoYaAgregado(mac) && cantidadNodos < MAX_NODOS) {
    nodosAgregados[cantidadNodos] = mac;
    nombresNodos[cantidadNodos] = nombre;
    cantidadNodos++;
    Serial.println("Nodo agregado: " + nombre + " (" + mac + ")");
  }
}

bool msgYaRecibido(String msgID) {
  for (int i = 0; i < cantidadMsgs; i++) {
    if (msgIDsRecibidos[i] == msgID) return true;
  }
  return false;
}

void agregarMsgID(String msgID) {
  if (cantidadMsgs < MAX_MSGS) {
    msgIDsRecibidos[cantidadMsgs++] = msgID;
  }
}

void reenviarMensaje(String msg, uint8_t *exceptMac) {
  for (int i = 0; i < cantidadNodos; i++) {
    uint8_t peerMac[6];
    sscanf(nodosAgregados[i].c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
           &peerMac[0], &peerMac[1], &peerMac[2],
           &peerMac[3], &peerMac[4], &peerMac[5]);
    if (!exceptMac || memcmp(peerMac, exceptMac, 6) != 0) {
      esp_now_send(peerMac, (uint8_t *)msg.c_str(), msg.length() + 1);
    }
  }
}

void enviarAck(String msgID, String destMac) {
  String ackMsg = "ACK|" + msgID + "|" + localMac;
  uint8_t peerMac[6];
  sscanf(destMac.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
         &peerMac[0], &peerMac[1], &peerMac[2],
         &peerMac[3], &peerMac[4], &peerMac[5]);
  esp_now_send(peerMac, (uint8_t *)ackMsg.c_str(), ackMsg.length() + 1);
}

// <<<<< MODIFICADO
bool dfsBuscarYEnviar(String objetivo, String msgID, String contenido, String origen, std::vector<String>& visitados) {
  visitados.push_back(localMac);
  if (objetivo == localMac) {
    Serial.println("Mensaje recibido: " + contenido);
    enviarAck(msgID, origen);
    return true;
  }

  bool entregado = false;

  for (int i = 0; i < cantidadNodos; i++) {
    String vecino = nodosAgregados[i];
    if (std::find(visitados.begin(), visitados.end(), vecino) == visitados.end()) {
      uint8_t peerMac[6];
      sscanf(vecino.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
             &peerMac[0], &peerMac[1], &peerMac[2],
             &peerMac[3], &peerMac[4], &peerMac[5]);

      String ruta = "SEND|" + objetivo + "|" + msgID + "|" + contenido;
      esp_err_t result = esp_now_send(peerMac, (uint8_t *)ruta.c_str(), ruta.length() + 1);
      if (result == ESP_OK) entregado = true;
    }
  }

  return entregado;
}

void OnDataRecv(const esp_now_recv_info_t *recvInfo, const uint8_t *incomingData, int len) {
  if (!recepcionActiva) return;

  String msg = String((char*)incomingData);
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
           recvInfo->src_addr[0], recvInfo->src_addr[1], recvInfo->src_addr[2],
           recvInfo->src_addr[3], recvInfo->src_addr[4], recvInfo->src_addr[5]);
  String senderMac(macStr);

  if (msg.startsWith("JOIN|")) {
    int s1 = msg.indexOf('|');
    int s2 = msg.indexOf('|', s1 + 1);
    String nombreNodo = msg.substring(s2 + 1);
    agregarPeer(senderMac);
    agregarNodo(senderMac, nombreNodo);
  } else if (msg.startsWith("LEAVE|")) {
    for (int i = 0; i < cantidadNodos; i++) {
      if (nodosAgregados[i] == senderMac) {
        for (int j = i; j < cantidadNodos - 1; j++) {
          nodosAgregados[j] = nodosAgregados[j + 1];
          nombresNodos[j] = nombresNodos[j + 1];
        }
        cantidadNodos--;
        Serial.println("Nodo desconectado: " + senderMac);
        break;
      }
    }
  } else if (msg.startsWith("SEND|")) {
    int s1 = msg.indexOf('|'); int s2 = msg.indexOf('|', s1 + 1); int s3 = msg.indexOf('|', s2 + 1);
    String destMacStr = msg.substring(s1 + 1, s2);
    String msgID = msg.substring(s2 + 1, s3);
    String contenido = msg.substring(s3 + 1);
    if (!msgYaRecibido(msgID)) {
      agregarMsgID(msgID);
      std::vector<String> visitados;
      bool exito = dfsBuscarYEnviar(destMacStr, msgID, contenido, senderMac, visitados);  // <<<<< MODIFICADO
      if (!exito) {
        Serial.println("No se pudo entregar el mensaje a " + destMacStr);  // <<<<< MODIFICADO
      }
    }
  } else if (msg.startsWith("BROADCAST|")) {
    int s1 = msg.indexOf('|');
    int s2 = msg.indexOf('|', s1 + 1);
    String msgID = msg.substring(s1 + 1, s2);
    String contenido = msg.substring(s2 + 1);
    if (!msgYaRecibido(msgID)) {
      Serial.println("Mensaje BROADCAST recibido: " + contenido);
      agregarMsgID(msgID);
      reenviarMensaje(msg, (uint8_t *)recvInfo->src_addr);
    }
  } else if (msg.startsWith("ACK|")) {
    int s1 = msg.indexOf('|'); int s2 = msg.indexOf('|', s1 + 1);
    String msgID = msg.substring(s1 + 1, s2);
    String ackFrom = msg.substring(s2 + 1);
    Serial.println("ACK recibido de " + ackFrom + " para mensaje " + msgID);
  }
}

void agregarPeer(String mac) {
  uint8_t peerMac[6];
  sscanf(mac.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
         &peerMac[0], &peerMac[1], &peerMac[2],
         &peerMac[3], &peerMac[4], &peerMac[5]);

  if (!esp_now_is_peer_exist(peerMac)) {
    esp_now_peer_info_t peerInfo;
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, peerMac, 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  }
}

void mostrarMenu() {
  limpiarPantalla();
  Serial.println("Nodo: " + localID + " (" + localMac + ")");
  Serial.println("MENÚ PRINCIPAL");
  Serial.println("1. Enviar mensaje");
  Serial.println("2. Ver nodos conectados");
  Serial.println("3. Agregar nodo (JOIN)");
  Serial.println("4. Enviar BROADCAST");
  Serial.println("5. Enviar LEAVE y desconectar");
  Serial.println("6. Activar recepción de mensajes");
  Serial.print("Selecciona una opción (1-6): ");
  menuActivo = true;
}

void ejecutarOpcion(String opcion) {
  if (opcion == "1") {
    Serial.println("Escribe la MAC de destino:");
    while (!Serial.available());
    String macDestino = Serial.readStringUntil('\n'); macDestino.trim();
    Serial.println("Escribe el mensaje:");
    while (!Serial.available());
    String mensaje = Serial.readStringUntil('\n'); mensaje.trim();
    String msgID = String(random(100000, 999999));
    std::vector<String> visitados;
    bool exito = dfsBuscarYEnviar(macDestino, msgID, mensaje, localMac, visitados);  // <<<<< MODIFICADO
    if (!exito) {
      Serial.println("No se pudo entregar el mensaje a " + macDestino);  // <<<<< MODIFICADO
    }
  } else if (opcion == "2") {
    mostrarListaNodos();
  } else if (opcion == "3") {
    Serial.println("MAC del nodo a agregar:");
    while (!Serial.available());
    String mac = Serial.readStringUntil('\n'); mac.trim();
    Serial.println("Nombre del nodo:");
    while (!Serial.available());
    String nombre = Serial.readStringUntil('\n'); nombre.trim();
    agregarPeer(mac);
    agregarNodo(mac, nombre);
    String joinMsg = "JOIN|" + localMac + "|" + localID;
    uint8_t peerMac[6];
    sscanf(mac.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
           &peerMac[0], &peerMac[1], &peerMac[2], &peerMac[3], &peerMac[4], &peerMac[5]);
    esp_now_send(peerMac, (uint8_t *)joinMsg.c_str(), joinMsg.length() + 1);
  } else if (opcion == "4") {
    Serial.println("Mensaje a enviar por BROADCAST:");
    while (!Serial.available());
    String mensaje = Serial.readStringUntil('\n'); mensaje.trim();
    String msgID = String(random(100000, 999999));
    String msg = "BROADCAST|" + msgID + "|" + mensaje;
    reenviarMensaje(msg, NULL);
  } else if (opcion == "5") {
    String leaveMsg = "LEAVE|" + localMac;
    reenviarMensaje(leaveMsg, NULL);
    for (int i = 0; i < cantidadNodos; i++) {
      uint8_t peerMac[6];
      sscanf(nodosAgregados[i].c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
             &peerMac[0], &peerMac[1], &peerMac[2], &peerMac[3], &peerMac[4], &peerMac[5]);
      esp_now_del_peer(peerMac);
    }
    cantidadNodos = 0;
    recepcionActiva = false;
    Serial.println("El Nodo se desconectó de la red.");
  } else if (opcion == "6") {
    recepcionActiva = true;
    Serial.println("Recepción reactivada.");
  }
  menuActivo = false;
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  delay(100);
  localMac = WiFi.macAddress();
  localMac.toUpperCase();
  Serial.println("MAC local: " + localMac);
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error al iniciar ESP-NOW");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);
}

void loop() {
  if (Serial.available()) {
    String entrada = Serial.readStringUntil('\n');
    entrada.trim();
    if (!menuActivo && entrada == "m") mostrarMenu();
    else if (menuActivo) ejecutarOpcion(entrada);
  }
}
