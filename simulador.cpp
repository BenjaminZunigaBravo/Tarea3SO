#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace std;

const int TAM_PUNTERO = 4;
const int MAX_BLOQUES = 10000000;
const int MAX_BLOQUES_MAPA = 512;
enum TipoBloque {
  BLOQUE_LIBRE = 0,
  BLOQUE_DATOS = 1,
  BLOQUE_INDICE = 2
};
enum MecanismoAsignacion {
  MEC_CONTIGUA = 1,
  MEC_ENLAZADA = 2,
  MEC_INDEXADA = 3
};
struct Archivo {
  int id;
  long tamBytes;
  int cantDatos;
  int cantIndices;
  vector<int> bloquesDatos;
  vector<int> bloquesIndices;
};
long discoMB = 0;
long bloqueKB = 0;
long tamMinKB = 0;
long tamMaxKB = 0;
int mecanismo = MEC_CONTIGUA;
long tamBloqueBytes = 0;
int totalBloques = 0;

vector<int> archivoEnBloque;
vector<int> tipoDeBloque;
int bloquesLibres = 0;
vector<Archivo> archivosActivos;

int proximoId = 1;
int archivosCreados = 0;
int archivosEliminados = 0;

long totalAccesos = 0;
long sumaPasosAcceso = 0;
long minPasosAcceso = 0;
long maxPasosAcceso = 0;

vector<double> historialFrag;
mt19937 generador;

long redondearArriba(long dividendo, long divisor) {
  return (dividendo + divisor - 1) / divisor;
}

long azarEntre(long minVal, long maxVal) {
  uniform_int_distribution<long> dist(minVal, maxVal);
  return dist(generador);
}

string etiquetaMecanismo(int mec) {
  if (mec == MEC_CONTIGUA) return "contigua";
  if (mec == MEC_ENLAZADA) return "enlazada";
  return "indexada";
}

string formatoReloj(int seg) {
  ostringstream out;
  out << "[t=" << setw(3) << seg << "s]";
  return out.str();
}

string resumirBloques(const vector<int>& bloques) {
  ostringstream out;
  int tramosMostrados = 0;
  int i = 0;
  int n = static_cast<int>(bloques.size());

  while (i < n) {
    if (tramosMostrados == 12) {
      out << ",...";
      break;
    }
    if (tramosMostrados > 0) out << ",";

    int fin = i;
    while (fin + 1 < n && bloques[fin + 1] == bloques[fin] + 1) {
      fin++;
    }

    out << bloques[i];
    if (fin > i) out << "-" << bloques[fin];

    i = fin + 1;
    tramosMostrados++;
  }
  return out.str();
}

void calcularBloquesNecesarios(long tamBytes, int& cantDatos, int& cantIndices) {
  cantIndices = 0;

  if (mecanismo == MEC_CONTIGUA) {
    cantDatos = redondearArriba(tamBytes, tamBloqueBytes);
  } else if (mecanismo == MEC_ENLAZADA) {
    long bytesUtiles = tamBloqueBytes - TAM_PUNTERO;
    cantDatos = redondearArriba(tamBytes, bytesUtiles);
  } else {
    cantDatos = redondearArriba(tamBytes, tamBloqueBytes);
    long punterosPorBloque = tamBloqueBytes / TAM_PUNTERO;

    if (cantDatos <= punterosPorBloque) {
      cantIndices = 1;
    } else {
      cantIndices = redondearArriba(cantDatos - punterosPorBloque, punterosPorBloque - 1) + 1;
    }
  }
}

void marcarBloqueOcupado(int idxBloque, int idArchivo, int tipo) {
  archivoEnBloque[idxBloque] = idArchivo;
  tipoDeBloque[idxBloque] = tipo;
  bloquesLibres--;
}

void marcarBloqueLibre(int idxBloque) {
  archivoEnBloque[idxBloque] = -1;
  tipoDeBloque[idxBloque] = BLOQUE_LIBRE;
  bloquesLibres++;
}

int buscarHuecoContiguo(int cantidadNecesaria) {
  int libresSeguidos = 0;
  for (int b = 0; b < totalBloques; b++) {
    if (archivoEnBloque[b] == -1) {
      libresSeguidos++;
      if (libresSeguidos == cantidadNecesaria) {
        return b - cantidadNecesaria + 1;
      }
    } else {
      libresSeguidos = 0;
    }
  }
  return -1;
}

int asignarEspacio(Archivo& archivo) {
  int totalNecesario = archivo.cantDatos + archivo.cantIndices;
  if (totalNecesario > bloquesLibres) {
    return 1;
  }

  if (mecanismo == MEC_CONTIGUA) {
    int inicio = buscarHuecoContiguo(archivo.cantDatos);
    if (inicio == -1) return 2;

    for (int i = 0; i < archivo.cantDatos; i++) {
      archivo.bloquesDatos.push_back(inicio + i);
    }
  } else {
    vector<int> candidatos;
    candidatos.reserve(totalNecesario);

    for (int b = 0; b < totalBloques && static_cast<int>(candidatos.size()) < totalNecesario; b++) {
      if (archivoEnBloque[b] == -1) {
        candidatos.push_back(b);
      }
    }

    for (int i = 0; i < archivo.cantIndices; i++) {
      archivo.bloquesIndices.push_back(candidatos[i]);
    }
    for (int i = archivo.cantIndices; i < totalNecesario; i++) {
      archivo.bloquesDatos.push_back(candidatos[i]);
    }
  }

  for (int b : archivo.bloquesDatos) {
    marcarBloqueOcupado(b, archivo.id, BLOQUE_DATOS);
  }
  for (int b : archivo.bloquesIndices) {
    marcarBloqueOcupado(b, archivo.id, BLOQUE_INDICE);
  }
  return 0;
}

double calcularFragmentacionExterna(int& libresContados, int& cantHuecos, int& huecoMasGrande) {
  libresContados = 0;
  cantHuecos = 0;
  huecoMasGrande = 0;

  int rachaLibre = 0;
  for (int b = 0; b < totalBloques; b++) {
    if (archivoEnBloque[b] == -1) {
      libresContados++;
      if (rachaLibre == 0) cantHuecos++;
      rachaLibre++;
      if (rachaLibre > huecoMasGrande) huecoMasGrande = rachaLibre;
    } else {
      rachaLibre = 0;
    }
  }

  if (libresContados == 0) return 0.0;
  return 100.0 * (1.0 - static_cast<double>(huecoMasGrande) / libresContados);
}

double fragmentacionActual() {
  int libresTmp, huecosTmp, mayorTmp;
  return calcularFragmentacionExterna(libresTmp, huecosTmp, mayorTmp);
}

void imprimirMapaDisco() {
  if (totalBloques > MAX_BLOQUES_MAPA) return;

  const string simbolos = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
  cout << "  Mapa del disco ('.' libre, '#' índice, letra/número = ID archivo % 62):\n";

  for (int b = 0; b < totalBloques; b++) {
    if (b % 64 == 0) cout << "  ";

    if (tipoDeBloque[b] == BLOQUE_LIBRE) {
      cout << '.';
    } else if (tipoDeBloque[b] == BLOQUE_INDICE) {
      cout << '#';
    } else {
      cout << simbolos[archivoEnBloque[b] % 62];
    }

    if (b % 64 == 63 || b == totalBloques - 1) cout << "\n";
  }
  cout << "\n";
}

void imprimirResumenFinal(int segundoActual, const string& razonFin) {
  int totalDatos = 0;
  int totalIndices = 0;
  for (const Archivo& a : archivosActivos) {
    totalDatos += a.cantDatos;
    totalIndices += a.cantIndices;
  }

  int bloquesUsados = totalBloques - bloquesLibres;

  int libresFinal, huecosFinal, huecoMayorFinal;
  double fragFinal = calcularFragmentacionExterna(libresFinal, huecosFinal, huecoMayorFinal);

  double sumaFrag = 0.0;
  double maxFrag = 0.0;
  for (double muestra : historialFrag) {
    sumaFrag += muestra;
    if (muestra > maxFrag) maxFrag = muestra;
  }
  double promFrag = historialFrag.empty() ? 0.0 : sumaFrag / historialFrag.size();

  cout << "\n=== FIN DE LA SIMULACIÓN (t=" << segundoActual << " s) ===\n";
  cout << "Motivo: " << razonFin << "\n\n";
  cout << fixed << setprecision(2);

  cout << "-- Uso del disco --\n";
  cout << "Bloques ocupados: " << bloquesUsados << " de " << totalBloques
       << " (" << (100.0 * bloquesUsados / totalBloques) << "%)\n";
  cout << "  Datos: " << totalDatos << "\n";
  if (mecanismo == MEC_INDEXADA) {
    cout << "  Índices: " << totalIndices << "\n";
  }
  if (mecanismo == MEC_ENLAZADA) {
    cout << "  Bytes usados en punteros (dentro de bloques de datos): "
         << static_cast<long>(totalDatos) * TAM_PUNTERO << "\n";
  }
  cout << "Bloques libres: " << bloquesLibres << "\n\n";

  cout << "-- Estado de archivos --\n";
  cout << "Creados: " << archivosCreados
       << " | Eliminados: " << archivosEliminados
       << " | Activos al terminar: " << archivosActivos.size() << "\n\n";

  cout << "-- Fragmentación externa --\n";
  cout << "Al finalizar: " << fragFinal << "% (" << huecosFinal << " huecos, mayor de "
       << huecoMayorFinal << " bloques, " << libresFinal << " libres)\n";
  cout << "Promedio registrado: " << promFrag << "% | Pico máximo: " << maxFrag
       << "% (" << historialFrag.size() << " mediciones)\n\n";

  cout << "-- Costo de acceso a bloques --\n";
  if (totalAccesos == 0) {
    cout << "No hubo lecturas simuladas (la simulación terminó antes de t=30 s).\n";
  } else {
    double promedioPasos = static_cast<double>(sumaPasosAcceso) / totalAccesos;
    cout << "Lecturas simuladas: " << totalAccesos
         << " | Promedio: " << promedioPasos
         << " | Mínimo: " << minPasosAcceso
         << " | Máximo: " << maxPasosAcceso << "\n";
  }

  imprimirMapaDisco();
}

bool eventoCrearArchivo(int segundoActual, string& razonFin) {
  Archivo nuevo;
  nuevo.id = proximoId;
  nuevo.tamBytes = azarEntre(tamMinKB, tamMaxKB) * 1024;
  calcularBloquesNecesarios(nuevo.tamBytes, nuevo.cantDatos, nuevo.cantIndices);

  int totalBloquesArchivo = nuevo.cantDatos + nuevo.cantIndices;
  int estado = asignarEspacio(nuevo);

  if (estado != 0) {
    cout << formatoReloj(segundoActual) << " CREAR    archivo #" << nuevo.id
         << " | " << (nuevo.tamBytes / 1024) << " KB"
         << " | pide " << totalBloquesArchivo << " bloques"
         << " | libres: " << bloquesLibres << " -> NO SE PUDO CREAR\n";

    if (estado == 1) {
      razonFin = "Ya no queda suficiente espacio libre en el disco para el archivo.";
    } else {
      razonFin = "Hay espacio libre en total, pero la fragmentación externa impide encontrar un bloque contiguo.";
    }
    return false;
  }

  proximoId++;
  archivosCreados++;

  cout << formatoReloj(segundoActual) << " CREAR    archivo #" << nuevo.id
       << " | " << (nuevo.tamBytes / 1024) << " KB | " << totalBloquesArchivo << " bloques";
  if (mecanismo == MEC_INDEXADA) {
    cout << " (" << nuevo.cantDatos << " datos + " << nuevo.cantIndices << " índice)";
  }
  cout << " | datos: " << resumirBloques(nuevo.bloquesDatos);
  if (mecanismo == MEC_INDEXADA) {
    cout << " | índice: " << resumirBloques(nuevo.bloquesIndices);
  }
  if (mecanismo == MEC_ENLAZADA) {
    cout << " (inicia en bloque " << nuevo.bloquesDatos.front() << ")";
  }
  cout << "\n";

  archivosActivos.push_back(nuevo);
  historialFrag.push_back(fragmentacionActual());
  return true;
}

void eventoEliminarArchivo(int segundoActual) {
  if (archivosActivos.empty()) {
    cout << formatoReloj(segundoActual) << " ELIMINAR sin archivos activos para borrar\n";
    return;
  }

  int indiceElegido = static_cast<int>(azarEntre(0, static_cast<long>(archivosActivos.size()) - 1));
  Archivo objetivo = archivosActivos[indiceElegido];

  archivosActivos[indiceElegido] = archivosActivos.back();
  archivosActivos.pop_back();

  for (int b : objetivo.bloquesDatos) marcarBloqueLibre(b);
  for (int b : objetivo.bloquesIndices) marcarBloqueLibre(b);
  archivosEliminados++;

  cout << formatoReloj(segundoActual) << " ELIMINAR archivo #" << objetivo.id
       << " | " << (objetivo.tamBytes / 1024) << " KB"
       << " | libera " << (objetivo.cantDatos + objetivo.cantIndices)
       << " bloques (" << resumirBloques(objetivo.bloquesDatos) << ")\n";

  historialFrag.push_back(fragmentacionActual());
}

void eventoAccederArchivo(int segundoActual) {
  if (archivosActivos.empty()) {
    cout << formatoReloj(segundoActual) << " ACCESO   sin archivos activos para leer\n";
    return;
  }

  int idxArchivo = static_cast<int>(azarEntre(0, static_cast<long>(archivosActivos.size()) - 1));
  Archivo& archivo = archivosActivos[idxArchivo];
  long offsetByte = azarEntre(0, archivo.tamBytes - 1);

  long bloqueLogico = 0;
  int bloqueFisico = 0;
  long pasos = 0;
  ostringstream explicacion;

  if (mecanismo == MEC_CONTIGUA) {
    bloqueLogico = offsetByte / tamBloqueBytes;
    bloqueFisico = archivo.bloquesDatos[bloqueLogico];
    pasos = 1;
    explicacion << "salto directo: inicio (" << archivo.bloquesDatos.front()
                << ") + desplazamiento " << bloqueLogico;
  } else if (mecanismo == MEC_ENLAZADA) {
    long utilesPorBloque = tamBloqueBytes - TAM_PUNTERO;
    bloqueLogico = offsetByte / utilesPorBloque;
    bloqueFisico = archivo.bloquesDatos[bloqueLogico];
    pasos = bloqueLogico + 1;
    explicacion << "recorre cadena desde bloque " << archivo.bloquesDatos.front()
                << " (" << bloqueLogico << " punteros seguidos)";
  } else {
    bloqueLogico = offsetByte / tamBloqueBytes;
    bloqueFisico = archivo.bloquesDatos[bloqueLogico];

    long punterosPorBloque = tamBloqueBytes / TAM_PUNTERO;
    long cantBloquesIndice = static_cast<long>(archivo.bloquesIndices.size());
    long cubiertosPorIntermedios = (cantBloquesIndice - 1) * (punterosPorBloque - 1);

    long idxBloqueIndice;
    if (bloqueLogico < cubiertosPorIntermedios) {
      idxBloqueIndice = bloqueLogico / (punterosPorBloque - 1);
    } else {
      idxBloqueIndice = cantBloquesIndice - 1;
    }

    pasos = (idxBloqueIndice + 1) + 1;
    explicacion << "revisa " << (idxBloqueIndice + 1)
                << " bloque(s) de índice (hasta el " << archivo.bloquesIndices[idxBloqueIndice]
                << ") y luego lee el bloque de datos";
  }

  totalAccesos++;
  sumaPasosAcceso += pasos;
  if (totalAccesos == 1 || pasos < minPasosAcceso) minPasosAcceso = pasos;
  if (pasos > maxPasosAcceso) maxPasosAcceso = pasos;

  cout << formatoReloj(segundoActual) << " ACCESO   archivo #" << archivo.id
       << " | byte " << offsetByte << " (" << fixed << setprecision(1)
       << (offsetByte / 1024.0) << " KB)"
       << " | bloque lógico " << bloqueLogico << " -> físico " << bloqueFisico
       << " | accesos: " << pasos << "\n";
  cout << "           " << explicacion.str() << "\n";
}

string leerLineaLimpia(const string& prompt) {
  cout << prompt << flush;
  string linea;
  if (!getline(cin, linea)) {
    cerr << "\nSe cerró la entrada antes de terminar de pedir los datos.\n";
    exit(1);
  }
  size_t inicio = linea.find_first_not_of(" \t\r\n");
  if (inicio == string::npos) return "";
  size_t fin = linea.find_last_not_of(" \t\r\n");
  return linea.substr(inicio, fin - inicio + 1);
}

bool parsearEntero(const string& texto, long& salida) {
  if (texto.empty()) return false;
  char* finalPtr = nullptr;
  salida = strtol(texto.c_str(), &finalPtr, 10);
  return *finalPtr == '\0';
}

long leerEnteroEnRango(const string& prompt, long minimo, long maximo) {
  while (true) {
    long valor;
    if (parsearEntero(leerLineaLimpia(prompt), valor) && valor >= minimo && valor <= maximo) {
      return valor;
    }
    cout << "  Por favor, ingresa un número entero entre " << minimo << " y " << maximo << ".\n";
  }
}

int leerMecanismo() {
  while (true) {
    string entrada = leerLineaLimpia("Mecanismo de asignación (contigua / enlazada / indexada): ");
    for (char& ch : entrada) {
      ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }

    if (entrada == "contigua" || entrada == "1") return MEC_CONTIGUA;
    if (entrada == "enlazada" || entrada == "2") return MEC_ENLAZADA;
    if (entrada == "indexada" || entrada == "3") return MEC_INDEXADA;

    cout << "  No entendí esa opción. Escribe contigua, enlazada o indexada (o 1, 2, 3).\n";
  }
}

void configurarSimulacion() {
  discoMB = leerEnteroEnRango("Tamaño del disco (MB): ", 1, 100000);

  while (true) {
    bloqueKB = leerEnteroEnRango("Tamaño de cada bloque (KB): ", 1, discoMB * 1024);
    long cantEstimada = (discoMB * 1024) / bloqueKB;
    if (cantEstimada <= MAX_BLOQUES) break;

    cout << "  Quedarían demasiados bloques (" << cantEstimada << "). El límite es "
         << MAX_BLOQUES << "; prueba con un bloque más grande.\n";
  }

  tamBloqueBytes = bloqueKB * 1024;
  totalBloques = static_cast<int>((discoMB * 1024) / bloqueKB);

  mecanismo = leerMecanismo();
  tamMinKB = leerEnteroEnRango("Tamaño mínimo de archivo (KB): ", 1, discoMB * 1024);

  while (true) {
    tamMaxKB = leerEnteroEnRango("Tamaño máximo de archivo (KB): ", tamMinKB, discoMB * 1024);
    int datosPrueba, indicesPrueba;
    calcularBloquesNecesarios(tamMaxKB * 1024, datosPrueba, indicesPrueba);
    if (datosPrueba + indicesPrueba <= totalBloques) break;

    cout << "  Ese tamaño máximo excede la capacidad real del disco (incluyendo índices/punteros).\n";
  }
}

void mostrarAyuda(const char* nombreBinario) {
  cerr << "Uso: " << nombreBinario << " [--semilla N] [--velocidad N]\n"
       << "  --semilla N     fija la semilla aleatoria para repetir pruebas\n"
       << "  --velocidad N   multiplica la velocidad del reloj (1 a 1000; por defecto 1)\n";
}

int main(int argc, char** argv) {
  unsigned semilla = random_device{}();
  int velocidad = 1;

  for (int i = 1; i < argc; i++) {
    string arg = argv[i];
    long valor;

    if (arg == "--semilla" && i + 1 < argc && parsearEntero(argv[i + 1], valor) && valor >= 0) {
      semilla = static_cast<unsigned>(valor);
      i++;
    } else if (arg == "--velocidad" && i + 1 < argc && parsearEntero(argv[i + 1], valor) &&
               valor >= 1 && valor <= 1000) {
      velocidad = static_cast<int>(valor);
      i++;
    } else {
      mostrarAyuda(argv[0]);
      return 1;
    }
  }

  generador.seed(semilla);

  cout << "=== Simulador de asignación de archivos (Sistemas Operativos) ===\n";
  configurarSimulacion();

  archivoEnBloque.assign(totalBloques, -1);
  tipoDeBloque.assign(totalBloques, BLOQUE_LIBRE);
  bloquesLibres = totalBloques;

  cout << unitbuf;
  cout << "\n=== Simulación en marcha ===\n";
  cout << "Disco: " << discoMB << " MB | Bloque: " << bloqueKB << " KB"
       << " | Bloques: " << totalBloques
       << " | Asignación: " << etiquetaMecanismo(mecanismo) << "\n";
  cout << "Rango de archivos: " << tamMinKB << " - " << tamMaxKB << " KB\n";

  if (mecanismo == MEC_INDEXADA) {
    cout << "Punteros por bloque índice: " << (tamBloqueBytes / TAM_PUNTERO) << "\n";
  }
  if (mecanismo == MEC_ENLAZADA) {
    cout << "Carga útil por bloque: " << (tamBloqueBytes - TAM_PUNTERO) << " bytes\n";
  }

  cout << "Reglas: se crea un archivo cada 2 s; desde t=30 s, cada 5 s se elimina y accede a uno.\n\n";
  imprimirMapaDisco();

  auto intervaloTick = chrono::milliseconds(1000 / velocidad);
  auto proximoTick = chrono::steady_clock::now();
  string razonFin;
  int segundo = 0;

  while (true) {
    segundo++;
    proximoTick += intervaloTick;
    this_thread::sleep_until(proximoTick);

    if (segundo % 2 == 0) {
      if (!eventoCrearArchivo(segundo, razonFin)) break;
    }

    if (segundo >= 30 && segundo % 5 == 0) {
      eventoEliminarArchivo(segundo);
      eventoAccederArchivo(segundo);

      int libresMedidos, huecosMedidos, mayorMedido;
      double frag = calcularFragmentacionExterna(libresMedidos, huecosMedidos, mayorMedido);
      historialFrag.push_back(frag);

      cout << formatoReloj(segundo) << " FRAGMENTACIÓN externa: " << fixed << setprecision(2)
           << frag << "% (libres=" << libresMedidos
           << ", huecos=" << huecosMedidos
           << ", hueco mayor=" << mayorMedido << ")\n";

      imprimirMapaDisco();
    }
  }

  imprimirResumenFinal(segundo, razonFin);
  return 0;
}
