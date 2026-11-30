#pragma once
#include <string>
#include <string_view>

namespace TrackBrowserLanguage {
struct Message { const char* key; const char* english; };
inline constexpr Message Messages[] = {
    {"title", "Tracks"},
    {"travel", "Travel"},
    {"choose", "Choose track"},
    {"prev", "Previous track"},
    {"next", "Next track"},
    {"airport", "Return to mainland Airport"},
    {"mainland", "Return to mainland"},
    {"artwork", "Artwork not supplied"},
    {"id", "Track {0}"},
    {"author", "Author: {0}"},
    {"version", "Version: {0}"},
    {"unknown", "Not specified"},
    {"native", "Native DLC"},
    {"no_repo", "Updates: no GitHub repository supplied"},
    {"not_checked", "Updates: not checked"},
    {"available", "Available for travel"},
    {"unavailable", "Track unavailable"},
    {"queued", "Travel queued. Resuming driving automatically."},
    {"refused", "Travel unavailable. Return to Airport first or wait for free roam."},
    {"description", "Storm Island and installed custom tracks."},
    {"checking", "Updates: checking GitHub"},
    {"check_failed", "Updates: GitHub check unavailable"},
    {"latest", "Latest release: {0} (version comparison unavailable)"},
    {"update", "Update available: {0}"},
    {"newer", "Installed version newer; latest: {0}"},
    {"current", "Up to date: {0}"},
};
struct Catalogue { const char* locale; std::string_view text; };
inline constexpr Catalogue Catalogues[] = {
    {"pl", u8R"(Trasy
Podróżuj
Wybierz trasę
Poprzednia trasa
Następna trasa
Wróć na lotnisko na kontynencie
Wróć na kontynent
Brak grafiki
Trasa {0}
Autor: {0}
Wersja: {0}
Nie podano
Oficjalne DLC
Aktualizacje: brak repozytorium GitHub
Aktualizacje: nie sprawdzono
Można podróżować
Trasa niedostępna
Podróż w kolejce. Jazda zostanie wznowiona automatycznie.
Podróż niedostępna. Wróć na lotnisko lub poczekaj na jazdę swobodną.
Storm Island i zainstalowane trasy niestandardowe.
Aktualizacje: sprawdzanie GitHub
Aktualizacje: nie udało się sprawdzić GitHub
Najnowsze wydanie: {0} (brak porównania wersji)
Dostępna aktualizacja: {0}
Zainstalowana wersja jest nowsza. Najnowsze wydanie: {0}
Aktualna wersja: {0})"},
    {"pt-BR", u8R"(Pistas
Viajar
Escolher pista
Pista anterior
Próxima pista
Voltar ao aeroporto do continente
Voltar ao continente
Arte não fornecida
Pista {0}
Autor: {0}
Versão: {0}
Não informado
DLC oficial
Atualizações: sem repositório no GitHub
Atualizações: não verificadas
Viagem disponível
Pista indisponível
Viagem na fila. A condução será retomada automaticamente.
Viagem indisponível. Volte ao aeroporto ou aguarde a direção livre.
Storm Island e pistas personalizadas instaladas.
Atualizações: consultando GitHub
Atualizações: falha na consulta ao GitHub
Versão mais recente: {0} (comparação indisponível)
Atualização disponível: {0}
A versão instalada é mais recente. Último lançamento: {0}
Versão atualizada: {0})"},
    {"de", u8R"(Strecken
Reisen
Strecke wählen
Vorherige Strecke
Nächste Strecke
Zum Flughafen auf dem Festland
Zurück zum Festland
Kein Bild verfügbar
Strecke {0}
Autor: {0}
Version: {0}
Keine Angabe
Offizieller DLC
Updates: kein GitHub-Repository
Updates: nicht geprüft
Reise verfügbar
Strecke nicht verfügbar
Reise vorgemerkt. Die Fahrt wird automatisch fortgesetzt.
Reise nicht verfügbar. Kehre zum Flughafen zurück oder warte auf die freie Fahrt.
Storm Island und installierte benutzerdefinierte Strecken.
Updates: GitHub wird geprüft
Updates: GitHub-Prüfung fehlgeschlagen
Neueste Version: {0} (Versionsvergleich nicht verfügbar)
Update verfügbar: {0}
Installierte Version ist neuer. Neueste Veröffentlichung: {0}
Aktuell: {0})"},
    {"fr", u8R"(Circuits
Voyager
Choisir un circuit
Circuit précédent
Circuit suivant
Retour à l'aéroport du continent
Retour au continent
Image indisponible
Circuit {0}
Auteur : {0}
Version : {0}
Non renseigné
DLC officiel
Mises à jour : aucun dépôt GitHub
Mises à jour : non vérifiées
Voyage disponible
Circuit indisponible
Voyage en attente. La conduite reprend automatiquement.
Voyage indisponible. Retournez à l'aéroport ou attendez la conduite libre.
Storm Island et les circuits personnalisés installés.
Mises à jour : vérification sur GitHub
Mises à jour : échec de la vérification sur GitHub
Dernière version : {0} (comparaison indisponible)
Mise à jour disponible : {0}
La version installée est plus récente. Dernière publication : {0}
À jour : {0})"},
    {"es-ES", u8R"(Circuitos
Viajar
Elegir circuito
Circuito anterior
Circuito siguiente
Volver al aeropuerto del continente
Volver al continente
Imagen no disponible
Circuito {0}
Autor: {0}
Versión: {0}
Sin especificar
DLC oficial
Actualizaciones: sin repositorio de GitHub
Actualizaciones: sin comprobar
Viaje disponible
Circuito no disponible
Viaje en cola. La conducción se reanudará automáticamente.
Viaje no disponible. Vuelve al aeropuerto o espera al modo libre.
Storm Island y circuitos personalizados instalados.
Actualizaciones: consultando GitHub
Actualizaciones: no se pudo consultar GitHub
Última versión: {0} (comparación no disponible)
Actualización disponible: {0}
La versión instalada es más reciente. Última publicación: {0}
Versión actualizada: {0})"},
    {"it", u8R"(Circuiti
Viaggia
Scegli circuito
Circuito precedente
Circuito successivo
Torna all'aeroporto sulla terraferma
Torna sulla terraferma
Immagine non disponibile
Circuito {0}
Autore: {0}
Versione: {0}
Non specificato
DLC ufficiale
Aggiornamenti: nessun repository GitHub
Aggiornamenti: non verificati
Viaggio disponibile
Circuito non disponibile
Viaggio in coda. La guida riprenderà automaticamente.
Viaggio non disponibile. Torna all'aeroporto o attendi la guida libera.
Storm Island e circuiti personalizzati installati.
Aggiornamenti: controllo di GitHub
Aggiornamenti: controllo di GitHub non riuscito
Ultima versione: {0} (confronto non disponibile)
Aggiornamento disponibile: {0}
La versione installata è più recente. Ultima pubblicazione: {0}
Versione aggiornata: {0})"},
    {"ja", u8R"(コース
移動
コース選択
前のコース
次のコース
本土の空港に戻る
本土に戻る
写真なし
コース {0}
作者: {0}
バージョン: {0}
未設定
公式 DLC
更新: GitHub なし
更新: 未確認
移動可能
コース利用不可
移動を予約しました。自動でドライブを再開します。
移動できません。空港に戻るかフリードライブをお待ちください。
Storm Island と追加コース。
更新: GitHub を確認中
更新: GitHub を確認できません
最新: {0} (バージョン確認不可)
更新あり: {0}
使用中の方が新しいです。最新公開版: {0}
最新です: {0})"},
    {"ko", u8R"(트랙
이동
트랙 선택
이전 트랙
다음 트랙
본토 공항으로 돌아가기
본토로 돌아가기
이미지 없음
트랙 {0}
제작자: {0}
버전: {0}
지정되지 않음
공식 DLC
업데이트: GitHub 없음
업데이트: 확인 안 함
이동 가능
트랙 이용 불가
이동 대기 중입니다. 주행이 자동으로 다시 시작됩니다.
이동할 수 없습니다. 공항으로 돌아가거나 자유 주행을 기다리세요.
Storm Island 및 설치한 사용자 지정 트랙.
업데이트: GitHub 확인 중
업데이트: GitHub 확인 불가
최신 버전: {0} (비교 불가)
업데이트 가능: {0}
설치한 버전이 더 최신입니다. 최신 공개 버전: {0}
최신 버전 사용 중: {0})"},
    {"zh-Hant", u8R"(賽道
前往
選擇賽道
上一條賽道
下一條賽道
返回本島機場
返回本島
沒有圖片
賽道 {0}
作者: {0}
版本: {0}
未指定
正式 DLC
更新: 沒有 GitHub 資料
更新: 尚未確認
可以前往
無法使用賽道
已安排移動。將自動繼續駕駛。
無法前往。請先返回機場或等待自由駕駛。
Storm Island 和已安裝的自訂賽道。
更新: 正在確認 GitHub
更新: 無法確認 GitHub
最新版本: {0} (無法比較版本)
有更新: {0}
已安裝更新的版本。最新公開版本: {0}
已是最新版本: {0})"},
    {"cs", u8R"(Tratě
Cestovat
Vybrat trať
Předchozí trať
Další trať
Zpět na letiště na pevnině
Zpět na pevninu
Obrázek není k dispozici
Trať {0}
Autor: {0}
Verze: {0}
Neuvedeno
Oficiální DLC
Aktualizace: bez repozitáře na GitHubu
Aktualizace: neověřeny
Lze cestovat
Trať není k dispozici
Cesta je ve frontě. Jízda bude automaticky pokračovat.
Cesta není k dispozici. Vraťte se na letiště nebo počkejte na volnou jízdu.
Storm Island a nainstalované vlastní tratě.
Aktualizace: kontrola GitHubu
Aktualizace: kontrola GitHubu selhala
Nejnovější verze: {0} (porovnání není k dispozici)
Aktualizace k dispozici: {0}
Nainstalovaná verze je novější. Poslední vydání: {0}
Aktuální verze: {0})"},
    {"hu", u8R"(Pályák
Utazás
Pálya kiválasztása
Előző pálya
Következő pálya
Vissza a szárazföldi reptérre
Vissza a szárazföldre
Nincs kép
Pálya {0}
Készítő: {0}
Verzió: {0}
Nincs megadva
Hivatalos DLC
Frissítések: nincs GitHub-tárhely
Frissítések: nincs ellenőrizve
Utazás elérhető
A pálya nem elérhető
Utazás sorba állítva. A vezetés automatikusan folytatódik.
Az utazás nem elérhető. Térj vissza a reptérre vagy várj a szabad vezetésre.
Storm Island és a telepített egyéni pályák.
Frissítések: GitHub ellenőrzése
Frissítések: a GitHub ellenőrzése sikertelen
Legújabb verzió: {0} (az összehasonlítás nem elérhető)
Frissítés elérhető: {0}
A telepített verzió újabb. Legújabb kiadás: {0}
Naprakész: {0})"},
    {"ru", u8R"(Трассы
Перейти
Выбрать трассу
Предыдущая трасса
Следующая трасса
В аэропорт на материке
На материк
Нет изображения
Трасса {0}
Автор: {0}
Версия: {0}
Не указано
Официальное DLC
Обновления: нет репозитория GitHub
Обновления: не проверены
Переход доступен
Трасса недоступна
Переход в очереди. Поездка продолжится автоматически.
Переход недоступен. Вернитесь в аэропорт или дождитесь свободной езды.
Storm Island и установленные пользовательские трассы.
Обновления: проверка GitHub
Обновления: проверка GitHub не удалась
Последняя версия: {0} (сравнение недоступно)
Доступно обновление: {0}
Установлена более новая версия. Последний выпуск: {0}
Установлена последняя версия: {0})"},
    {"nl", u8R"(Parcours
Reizen
Kies een parcours
Vorig parcours
Volgend parcours
Terug naar het vliegveld op het vasteland
Terug naar het vasteland
Geen afbeelding beschikbaar
Parcours {0}
Maker: {0}
Versie: {0}
Niet opgegeven
Officiële DLC
Updates: geen GitHub-repository
Updates: niet gecontroleerd
Reizen mogelijk
Parcours niet beschikbaar
Reis staat in de wachtrij. Het rijden wordt automatisch hervat.
Reis niet beschikbaar. Ga terug naar het vliegveld of wacht op vrij rijden.
Storm Island en geïnstalleerde aangepaste parcours.
Updates: GitHub controleren
Updates: GitHub-controle mislukt
Laatste versie: {0} (vergelijking niet beschikbaar)
Update beschikbaar: {0}
De geïnstalleerde versie is nieuwer. Laatste uitgave: {0}
Up-to-date: {0})"},
};
inline void Register(const FH2ModApi* api, FH2Mod* mod) {
    if (!FH2_L10N_HAS(api, add_translation)) return;
    for (const auto& catalogue : Catalogues) {
        std::string po;
        auto text = catalogue.text;
        for (const auto& message : Messages) {
            const auto newline = text.find('\n');
            po += std::string("msgctxt \"") + message.key + "\"\nmsgid \"" + message.english +
                  "\"\nmsgstr \"" + std::string(text.substr(0, newline)) + "\"\n\n";
            if (newline != std::string_view::npos) text.remove_prefix(newline + 1);
        }
        api->add_translation(mod, catalogue.locale, po.data(), po.size());
        if (std::string_view(catalogue.locale) == "es-ES")
            api->add_translation(mod, "es-MX", po.data(), po.size());
    }
}
}
