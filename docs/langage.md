# SimpleLayout — langage de mise en page `.layout` : spécification

Spécification d'un langage textuel décrivant la position, la taille, les polices et les couleurs
des widgets d'une IHM, et du comportement attendu du moteur qui l'affiche.

Ce document est le miroir français de [language.md](language.md), qui fait référence : mêmes
sections, mêmes blocs de code, les deux mis à jour dans la même modification.

Ce document ne dépend d'aucun langage de programmation ni d'aucune bibliothèque graphique : il doit
permettre d'écrire un moteur en C++, JavaScript, TypeScript, C, C#, Java, Rust… Ses termes
techniques sont les noms du code C++, et les types des § 8 et § 12.2 sont donnés pour lui. Les choix
propres à l'implémentation C++ de ce dépôt sont dans
[implementation-cpp.md](implementation-cpp.md).

Statut : proposition, avec un prototype C++ qui l'implémente (sorties SVG et ImGui). Exemple
complet : [10-player.layout](../examples/10-player.layout).

## Sommaire

- [0. Vocabulaire](#0-vocabulaire)
- [1. Principes](#1-principes)
- [2. Exemple](#2-exemple)
- [3. Lexique](#3-lexique)
- [4. Grammaire](#4-grammaire)
- [5. Structure d'un fichier](#5-structure-dun-fichier)
- [6. Valeurs et expressions](#6-valeurs-et-expressions)
- [7. Mise en page](#7-mise-en-page)
- [8. Widgets](#8-widgets)
- [9. Propriétés](#9-propriétés)
- [10. Fallbacks](#10-fallbacks)
- [11. Couleurs, polices, icônes et images](#11-couleurs-polices-icônes-et-images)
- [12. Événements](#12-événements)
- [13. Interface avec l'hôte](#13-interface-avec-lhôte)
- [14. Modèle de rendu](#14-modèle-de-rendu)
- [15. Diagnostics](#15-diagnostics)
- [16. Décisions et questions ouvertes](#16-décisions-et-questions-ouvertes)

## 0. Vocabulaire

| Terme | Sens |
|---|---|
| fichier | texte source en `.layout`, encodé en UTF-8 |
| moteur | programme qui analyse les fichiers, calcule la mise en page et dessine |
| hôte | application qui utilise le moteur : fournit les données, reçoit les actions |
| document de données | valeur au modèle JSON fournie par l'hôte |
| couleurs du moteur | six couleurs données par l'hôte à la création du moteur (§ 11.2) |
| sortie | destination du dessin : interactive (fenêtre) ou statique (SVG, PDF, HTML…) |
| frame | un passage de dessin complet d'une partie de l'arbre |

Les mots **doit**, **ne doit pas** et **peut** décrivent des exigences sur le moteur.

## 1. Principes

- **Déclaratif.** Un fichier décrit un arbre de widgets, leur mise en page et leur apparence. Il
  ne contient pas de logique métier : seulement une arithmétique de base entre parenthèses, des
  comparaisons, des conditions simples (§ 6.2) et quatre fonctions qui calculent une couleur
  (§ 11.1).
- **La hiérarchie est donnée par les accolades.** L'indentation n'a aucun sens pour l'analyse.
- **Les données viennent de l'hôte.** L'hôte passe un *scope global* (document de données) ;
  le fichier y lit les valeurs à afficher (`$tempo`), y compris des réglages d'apparence
  modifiables pendant l'exécution (`$theme.header_zoom`). Une seule notation, `$`, pour les
  valeurs de l'hôte comme pour celles déclarées dans le fichier (§ 5.10).
- **Les interactions repartent vers l'hôte.** Un clic, un changement de valeur appellent une
  *action* écrite comme un appel de fonction C (`chord_picker_open($i)`) ; l'hôte associe à
  chaque nom un traitement.
- **Le fichier n'écrit jamais les données.** Le scope global est seulement lu ; tout changement
  passe par une action, et l'hôte l'applique avec ses effets de bord.
- **Le comportement complexe reste dans l'hôte.** Un widget spécialisé est fourni par l'hôte et
  enregistré comme type ; le fichier ne fait que le placer et le styler.
- **Vérification au chargement.** Types, propriétés, symboles, styles et actions inconnus sont
  des erreurs détectées au chargement, avant tout dessin. Les noms lus dans le scope global ne
  sont vérifiés qu'au dessin, sauf en mode strict : l'hôte donne alors ses données au chargement
  (§ 13.1).
- **Indépendant de la sortie.** Le même fichier se dessine à l'identique dans toutes les sorties
  (§ 14).

Préfixes :

| Préfixe | Sens | Exemple |
|---|---|---|
| `$` | variable : déclarée dans le fichier, ou lue dans le scope global | `$pad`, `$tempo` |
| `#` juste après un type | identifiant du node | `Row #header {` |
| `#` en position de valeur | couleur hexadécimale | `color: #f2a33a;` |

## 2. Exemple

```
import "styles.layout";

$pad = 12px;
$gap = 8px;

component CountIn($caption, $value) {
    Button {
        use transport;
        Row {
            gap: 5px;
            align: center;
            Icon {
                icon: metronome;
                size: 14px;
            }
            Column {
                Label {
                    text: $caption;
                    font: ui 9px;
                }
                Label {
                    text: $value;
                    font: mono bold 11px;
                }
            }
        }
        on click: count_in_next();
    }
}

Column #main {
    Row #header;            // NodeRef: defined below (§ 5.8)
    Row {
        grow: 1;
        Column #center {
            flex: 999 1 520px;
            padding: 10px $pad;
            gap: $gap;
            Grid {
                columns: 4;
                gap: $gap;
                cell-height: 86px;
                for $bar, $i in $bars {
                    BarCell {
                        index: $i;
                        on click: chord_picker_open($i);
                    }
                }
            }
            if $keyboard_open {
                Keyboard {
                    height: 84px;
                    on press: keyboard_note_on($value);
                }
            }
        }
        Mixer #mixer {
            flex: 1 1 240px;
            min-width: 220px;
            max-width: 270px;
        }
    }
}

Row #header {
    height: 47px;
    padding: 0 $pad;
    gap: $gap;
    align: center;          // children vertically centered in the row
    background: #202329;
    border-bottom: 1px border;
    Button {
        icon: play;
        use primary;
        on click: transport_play();
    }
    Label {
        text: "{$tempo} BPM";
        font: mono bold 11px;
    }
    Spacer {
        grow: 1;
    }
    CountIn {
        caption: "Count-in";
        value: $count_in_text;      // not declared here: read from the global scope (§ 5.10)
    }
}
```

Par convention, une propriété par ligne ; la grammaire accepte plusieurs propriétés sur une
ligne, puisque chacune se termine par `;`. `BarCell`, `Keyboard` et `Mixer` sont des widgets
enregistrés par l'hôte (§ 13.5).

## 3. Lexique

### 3.1 Notation

Les grammaires des § 3 et 4 utilisent la notation EBNF du W3C : `a b` séquence, `a | b`
alternative, `a?` facultatif, `a*` zéro ou plus, `a+` un ou plus, `'x'` texte littéral,
`[a-z]` classe de caractères, `[^x]` tout caractère sauf `x`, `/* … */` commentaire.

### 3.2 Lexèmes

Le texte est découpé en lexèmes ; blancs et commentaires les séparent et sont ignorés.

```ebnf
Space     ::= ' ' | '\t' | '\r' | '\n'
Comment   ::= '//' [^\n]*

Keyword   ::= 'import' | 'style' | 'use' | 'component' | 'if' | 'else' | 'for' | 'in' | 'on'
            | 'event' | 'trigger' | 'true' | 'false' | 'null' | 'rgb' | 'lighten' | 'darken'
            | 'mix' | 'contrast'
TypeName  ::= [A-Z] [A-Za-z0-9_]*
Name      ::= [a-z_] [A-Za-z0-9_-]*             /* except keywords */
Variable  ::= '$' [a-z_] [A-Za-z0-9_]*           /* local or of the global scope (§ 5.10) */
Hash      ::= '#' [A-Za-z0-9_-]+
Number    ::= '-'? [0-9]+ ('.' [0-9]+)? Unit?
Unit      ::= 'px' | 'dpx' | '%' | 'em'
String    ::= '"' (StrChar | Escape)* '"'
StrChar   ::= [^"\\\n]
Escape    ::= '\\' ('"' | '\\' | 'n')
Punct     ::= '{' | '}' | '(' | ')' | '[' | ']' | ';' | ':' | ',' | '.' | '='
            | '+' | '-' | '*' | '/' | '!' | '==' | '!=' | '<' | '<=' | '>' | '>='
            | '&&' | '||' | '??' | '?'
```

Règles de découpage :

1. **Plus long lexème** : à chaque position, le lexème le plus long l'emporte (`<=` et non `<`
   puis `=` ; `min-width` est un seul `Name`).
2. **Mots-clés** : un `Name` égal à un mot-clé est ce mot-clé. Un mot-clé ne peut donc pas servir
   de nom de propriété, de symbole, de style ni d'action.
3. **Commentaires** : `//` commence un commentaire jusqu'à la fin de la ligne, en début ou en
   milieu de ligne, sauf à l'intérieur d'une chaîne. Il n'y a pas de commentaire `/* … */`.
4. **Signe moins** : un `-` immédiatement suivi d'un chiffre fait partie d'un `Number`, sauf entre
   parenthèses lorsque le lexème précédent est un opérande (`Number`, `String`, `Hash`,
   `Variable`, `Name`, `true`, `false`, `null`, `)` ou `]`) : c'est alors
   l'opérateur moins. Hors parenthèses, `0 -3` est donc une liste de deux nombres ; entre
   parenthèses, `($a -3)` est une soustraction.
5. **`#`** : le lexème `Hash` est interprété par la syntaxe selon sa place (§ 4.2).
6. Un caractère qui ne commence aucun lexème est une erreur de syntaxe.

Les noms d'actions et d'événements ne contiennent pas de `-` (vérifié après l'analyse).

### 3.3 Chaînes et interpolation

Dans une chaîne, `{` … `}` contient une expression (règle `Inner` du § 4.1, arithmétique
permise) dont la valeur est insérée sous forme de texte ; `{{` et `}}` donnent des accolades
littérales. Une accolade seule non fermée est une erreur de syntaxe. Le contenu de la chaîne est
analysé après son découpage, avec les mêmes règles lexicales. Un tableau ou un objet des données n'a
pas de texte : rien n'est inséré, avec un avertissement.

## 4. Grammaire

### 4.1 Syntaxe

```ebnf
Document   ::= Statement*
Statement  ::= Import | Declaration | Style | Component | Node

Import     ::= 'import' String ';'
Declaration ::= Variable '=' ValueList ';'
Style      ::= 'style' (Name | TypeName) '{' StyleItem* '}'
StyleItem  ::= Use | Property | StateBlock
StateBlock ::= ':' Name '{' (Use | Property)* '}'
Component  ::= 'component' TypeName '(' (Param (',' Param)*)? ')' Block
Param      ::= Variable | 'event' Name

Node       ::= TypeName NodeId? Block
NodeRef    ::= TypeName NodeId ';'
NodeId     ::= Hash
Block      ::= '{' Member* '}'
Member     ::= Use | Property | StateBlock | Handler | Declaration | If | For | NodeRef | Node
Use        ::= 'use' ValueList ';'
Property   ::= Name ':' Layer (',' Layer)* ';'
Layer      ::= ValueList ('/' ValueList)?
Handler    ::= 'on' Name ':' (Trigger | Call) ';'
Trigger    ::= 'trigger' Name Args
Call       ::= Name Args
Args       ::= '(' (Expr (',' Expr)*)? ')'
If         ::= 'if' Expr Block ('else' (If | Block))?
For        ::= 'for' Variable (',' Variable)? 'in' Expr Block
ValueList  ::= Expr+

/* Outside parentheses: comparisons and logic, without arithmetic */
Expr       ::= Or ('??' Or)*
Or         ::= And ('||' And)*
And        ::= Compare ('&&' Compare)*
Compare    ::= Unary (CmpOp Unary)?
Unary      ::= '!' Unary | Primary
Primary    ::= Literal | ImageFile | Ref | Name | '(' Inner ')'
Literal    ::= Number | String | Color | 'true' | 'false' | 'null'
Color      ::= Hash | 'rgb' '(' Inner ',' Inner ',' Inner (',' Inner)? ')'
             | ('lighten' | 'darken') '(' Inner ',' Inner ')'
             | 'mix' '(' Inner ',' Inner ',' Inner ')' | 'contrast' '(' Inner ')'
ImageFile  ::= 'image' '(' String ')'
Ref        ::= Variable Access*
Access     ::= '.' (Name | TypeName | Keyword) | '[' Expr ']'

/* Between parentheses: arithmetic and conditional expression in addition */
Inner      ::= InCoalesce ('?' Inner ':' Inner)?
InCoalesce ::= InOr ('??' InOr)*
InOr       ::= InAnd ('||' InAnd)*
InAnd      ::= InCompare ('&&' InCompare)*
InCompare  ::= Sum (CmpOp Sum)?
Sum        ::= Product (('+' | '-') Product)*
Product    ::= InUnary (('*' | '/') InUnary)*
InUnary    ::= ('!' | '-') InUnary | Primary
CmpOp      ::= '==' | '!=' | '<' | '<=' | '>' | '>='
```

### 4.2 Désambiguïsation

La grammaire se décide avec au plus trois lexèmes d'avance ; elle convient à une analyse
descendante récursive comme à un analyseur PEG ou à un générateur (ANTLR…). Une implémentation
doit accepter exactement ce langage, quelle que soit sa technique.

- `Member` et `Statement` se choisissent sur leurs premiers lexèmes : `Name ':'` → `Property` ;
  `':'` → `StateBlock` ; `use` → `Use` ; `style` (au niveau fichier) → `Style` ; `on` → `Handler` ;
  `Variable` → `Declaration` ; `if`, `for` ; `TypeName Hash ';'` → `NodeRef` ;
  `TypeName Hash? '{'` → `Node`.
- `ValueList` s'arrête au `;`, à la `,` ou au `/`, qui ne peuvent pas commencer une expression. Des
  listes séparées par des virgules ne sont permises que dans les propriétés `background-*` qui vont
  avec une image, et avec `/`, dans `background` (§ 9.3) ; sur toute autre propriété, c'est une
  erreur. Hors parenthèses, `/` n'est donc pas une division.
- `Hash` derrière un `TypeName` est un `NodeId` : il doit alors avoir la forme
  `'#' [a-z_] [A-Za-z0-9_-]*`. En position de valeur, c'est une `Color` : exactement 6 ou 8
  chiffres hexadécimaux. Autrement, c'est une erreur. Ainsi `Button #add {` est un identifiant
  et `color: #add;` une couleur incorrecte (3 chiffres).
- `Name` en position de valeur est un **symbole** ; dans `Call`, `Trigger` et `Param`, un nom
  d'action ou d'événement.
- `image` n'est pas un mot-clé : c'est aussi le nom d'une propriété (§ 9.22). En position de valeur,
  `image` directement suivi de `(` commence un `ImageFile` ; sinon c'est un `Name`.
- Après le `.` d'un `Access`, un mot-clé est un nom de champ : `$face.style` lit la clé `style`.

## 5. Structure d'un fichier

### 5.1 Node

```
Type #name {
    property: value ... ;
    on event: action(arguments);
    Child {
        ...
    }
}
```

L'identifiant `#name` est facultatif. Il permet à l'hôte de dessiner une partie de l'arbre
(§ 13.1), il sert aux `NodeRef` (§ 5.8) et à situer les diagnostics. Un node sans identifiant en
reçoit un, dérivé de son type et de son rang parmi ses frères. Deux frères ne doivent pas porter
le même identifiant.

Le **chemin** d'un node est la suite des identifiants depuis la racine, séparés par `/`
(`main/center/grid/2`) ; dans une répétition, l'index de l'itération y figure (§ 5.6). Il
identifie un widget d'une frame à l'autre (état transitoire, § 13.4) et dans les événements.

### 5.2 Déclarations

```
$pad = 12px;
$accent = rgb(242, 165, 65);
$caption_font = ui 9px;
$header_zoom = $header_zoom ?? 1.2;
```

`$name = value;` déclare une variable dans le scope courant (§ 5.10). La valeur peut utiliser
des littéraux, d'autres variables et l'arithmétique (§ 6.2). Une déclaration ne modifie jamais un
scope extérieur ni le scope global : elle crée ou masque un nom local. Les variables sont
réévaluées à chaque frame et ne gardent rien d'une frame à l'autre : ce qui doit durer est dans
les données de l'hôte.

Dans la partie droite, le nom déclaré désigne sa valeur précédente : celle du même bloc s'il y est
déjà déclaré, sinon celle de l'extérieur. Au niveau fichier, `$header_zoom = $header_zoom ?? 1.2;`
lit `header_zoom` dans le scope global et prend 1.2 s'il est absent : le réglage reste
modifiable par l'hôte, avec sa valeur par défaut dans le fichier.

### 5.3 Styles

```
style small {
    height: 20px;
    rounding: 5px;
    padding: 0 7px;
    font: ui 10px;
    icon-size: 12px;
}
style accent {
    use small;
    background: primary;
    color: #ffffff;
}
style Label {
    font: ui 11px;
}

Button #play {
    use accent ($wide ? large : null);
    text: "Play";
    if $compact {
        use small;
    }
}
```

- `style name { … }` (minuscule) : **style nommé**, jeu de propriétés appliqué par `use name;`. Il
  n'est lié à aucun type : ses propriétés, et celles des styles qu'il utilise, sont vérifiées sur
  chaque node qui l'utilise (`icon-size` appliqué à un `Label` est une erreur au chargement).
- `style Type { … }` (nom d'un type builtin) : **type style**, style par défaut de tous les nodes
  de ce type. Un type inconnu, un composant, ou une propriété inconnue de ce type, est une erreur
  au chargement.
- Le corps d'un style ne contient que des `use`, des propriétés et des blocs d'état (§ 5.11). Un
  node, un `NodeRef`, un `if`, un `for`, un handler ou une déclaration y est une erreur de syntaxe.
- `use a b;` applique des styles nommés, dans l'ordre, dans un node, une instance de composant, un
  `if` ou un style ; il équivaut à `use a; use b;`. Ses valeurs s'écrivent comme celles d'une
  propriété : nom de style, `($c ? a : b)`, variable (symbole, chaîne ou liste). `null` n'applique
  aucun style. Les `use` d'un style voient les mêmes scopes que ses propriétés (§ 5.10).
- **Un bloc s'applique de haut en bas, le dernier écrit l'emporte**, propriété par propriété, entre
  `use`, propriétés et `if` actifs :

  ```
  Row { use dense; gap: 8px; }              // 8px
  Row { gap: 8px; use dense; }              // gap of dense
  Row { if $c { gap: 4px; } gap: 8px; }     // 8px
  ```

- Le type style s'applique avant le bloc du node. Le bloc d'une instance de composant
  s'applique après celui de la racine du composant.
- Un **shorthand** vaut les propriétés qu'il couvre, écrites à sa place : `font` pour `font-name`,
  `font-weight`, `font-style` et `font-size` (§ 9.17), `margin`, `padding` et `border` pour leurs
  côtés, `background` pour les `background-*` (§ 9.3), `flex` pour `flex-grow`, `flex-shrink` et
  `flex-basis`, `grow: N` pour `flex: N 0 auto`. `padding-left: 4px; padding: 16px;` donne 16px à
  gauche ; `flex: 1 1 120px; flex-shrink: 10;` vaut `flex: 1 10 120px;`, et
  `flex-shrink: 10; grow: 1;` vaut `flex: 1 0 auto;`.
- Un nom de style écrit, même dans une branche non prise, est vérifié au chargement : style inconnu,
  propriété non applicable et styles qui s'utilisent en boucle sont des erreurs, comme une valeur
  écrite qui n'est ni un nom ni `null`. Un nom venu d'une variable est vérifié au dessin : le style
  ou la propriété en cause est ignoré, avec un avertissement.
- Un style nommé s'applique aussi à une partie d'un texte, par une balise du même nom (§ 9.28).

### 5.4 Composants

```
component CaptionCombo($caption, $items, $index, event change) {
    Column {
        Label {
            text: $caption;
        }
        Combo {
            items: $items;
            value: $index;
            on change: trigger change($value);
        }
    }
}

CaptionCombo #key {
    caption: "Key";
    items: $keys;
    index: $key;
    on change: key_set($value);
}
```

Un composant est un sous-arbre paramétré écrit dans un fichier, instancié comme un type. Son
corps contient exactement un node racine.

- Les propriétés de l'instance qui portent le nom d'un paramètre (sans `$`) lui donnent sa
  valeur ; un paramètre absent vaut `null`. Les autres propriétés (`grow`, `width`…)
  s'appliquent à la racine du composant.
- Un paramètre `event name` déclare un événement du composant. Dans le corps,
  `trigger name(value)` exécute le handler `on name` que l'instance lui a donné, avec
  `$value` égal à la valeur passée. Sans handler sur l'instance, `trigger` est sans effet.
  `trigger` passe au plus une valeur ; une seconde est une erreur au chargement.
- `trigger` n'est permis que dans un composant, sur un de ses paramètres `event`. Le mot
  `trigger` sépare les événements des actions : un composant peut déclarer `event change` même
  si une action `change` existe.
- Une instance ne peut poser de handler que sur ses paramètres `event` et sur les
  événements de la racine du composant.
- L'instance produit le même arbre que si le corps était écrit à sa place, les paramètres valant
  les valeurs données par l'instance. Ces valeurs sont évaluées dans le scope de l'instance, le
  corps dans celui du composant (§ 5.10, règle 2) : ce n'est donc pas une recopie textuelle. Une
  implémentation peut instancier au chargement ou au dessin.

Un composant peut en instancier d'autres, et lui-même dans le contenu de sa racine : un arbre des
données, de profondeur quelconque, est dessiné par un composant qui s'instancie pour chaque enfant
(§ 8.25). Les données arrêtent la récursion : un `for` sur un tableau vide, un `if`. Un composant
qui est sa propre racine, directement ou par les racines d'autres composants, est une erreur au
chargement. Au-delà de 100 instances imbriquées, une instance n'est pas dessinée, avec un
avertissement.

### 5.5 Conditions

```
if $keyboard_open {
    Keyboard {
        height: 84px;
    }
} else if $compact {
    Label {
        text: "…";
    }
} else {
    Button {
        text: "Show keyboard";
    }
}
```

Un `if` placé dans un node peut aussi contenir des propriétés et des `use`, qui surchargent ce qui
est écrit avant lui dans le node (§ 5.3) :

```
Button {
    background: control;
    if $loop {
        use accent;
    }
}
```

Un `if` n'a pas de scope : ses variables sont créées dans celui où il est écrit (§ 5.10).

Valeurs fausses : `null`, `false`, `0`, `""` ; toutes les autres sont vraies.

### 5.6 Répétitions

```
for $bar, $i in $bars {
    BarCell {
        index: $i;
    }
}
```

Parcourt un tableau ; `$i` (facultatif) est l'index à partir de 0. Une valeur qui n'est pas un
tableau ne produit aucune itération (avertissement). L'index de l'itération est ajouté au chemin
des nodes produits : les widgets répétés restent distincts.

L'état gardé par le moteur (texte en cours d'édition, appui, position de défilement, élément ouvert
d'un `Tree`…) suit ce chemin, donc l'index et non l'élément. Un élément inséré ou retiré fait
passer l'état des suivants à leurs voisins, et un texte en cours d'édition appelle alors l'action
d'un autre élément. Comme un conteneur ne doit pas être modifié pendant son propre parcours, l'hôte
n'insère, ne retire ni ne trie d'éléments pendant que l'utilisateur interagit avec la liste ; un
ajout à la fin est sans risque.

### 5.7 Import

`import "styles.layout";` rend visibles les variables, styles, composants et nodes de niveau
fichier du fichier importé. Le chemin est relatif, cherché dans cet ordre (§ 13.1) :

1. à côté du fichier courant, dans son dossier, sur disque ou dans l'arborescence mémoire de
   l'hôte ;
2. dans l'arborescence mémoire de l'hôte, depuis sa racine ;
3. dans les dossiers d'import de l'hôte, dans leur ordre.

Le premier fichier trouvé gagne. Un chemin absolu est une erreur ; `..` remonte au dossier parent,
mais pas au-dessus de la racine de l'arborescence mémoire. Un fichier trouvé nulle part est une
erreur au chargement, qui liste les endroits cherchés. Les nodes importés ne sont pas dessinés
d'office : ils servent aux `NodeRef` et peuvent être dessinés par leur identifiant. Importer deux
fois le même fichier, même par deux chemins différents, n'a pas d'effet de plus ; un import
circulaire est une erreur.

### 5.8 Node découpé (`NodeRef`)

Un node long peut être découpé : le parent ne garde qu'un **`NodeRef`** `Type #id;` à la place de
l'enfant, défini ailleurs au niveau fichier.

```
Row #header {
    align: center;
    Row #brand;             // defined below
    Column #song;
}

Row #brand {
    gap: 6px;
    Icon {
        icon: logo;
    }
}
```

- Le `NodeRef` occupe dans le parent la place de l'enfant (ordre de mise en page et de dessin).
- Il ne porte ni propriété ni bloc.
- Son type doit être celui de la définition (`Row #brand;` face à `Column #brand { … }` est une
  erreur au chargement).
- Une définition ne peut être référencée qu'une fois ; pour réutiliser un sous-arbre, on écrit un
  composant.
- Un `NodeRef` sans définition, ou une chaîne de `NodeRef` qui revient sur elle-même, est une
  erreur.
- Seuls les nodes de niveau fichier peuvent être référencés ; leurs identifiants sont uniques dans
  le fichier et ceux qu'il importe. La définition peut se trouver dans un fichier importé.
- Une définition référencée n'est plus une racine, mais reste dessinable seule.

L'arbre obtenu est le même que si l'enfant était écrit en place.

### 5.9 Ordre des déclarations

Au niveau fichier, l'ordre est libre : le moteur lit tous les fichiers, puis résout les
références. Styles, composants, variables et nodes référencés peuvent être utilisés avant leur
définition, et un `import` vaut quelle que soit sa place. L'ordre d'évaluation des variables
suit leurs dépendances ; une dépendance circulaire (`$a = ($b + 1); $b = ($a + 1);`) est une
erreur.

À l'intérieur d'un bloc, la lecture se fait **de haut en bas**. Une variable peut y être déclarée
plusieurs fois ; chaque lecture voit la dernière déclaration écrite au-dessus, et avant la première
le nom est cherché à l'extérieur :

```
Column {
    Label { text: "{$x}"; }   // outer $x
    $x = 1;
    Label { text: "{$x}"; }   // 1
    $x = 2;
    Label { text: "{$x}"; }   // 2
}
```

L'ordre compte aussi pour ce qui se voit :

- l'ordre des enfants est celui de la mise en page et du dessin (dans un `Stack`, le dernier est
  au-dessus) ;
- les `use`, les propriétés et les `if` d'un bloc s'appliquent dans l'ordre, le dernier l'emporte
  (§ 5.3).

Une même propriété écrite deux fois dans le même bloc est une erreur, même avec un `use` ou un `if`
entre les deux.

Convention : déclarations, styles et composants en tête de fichier, nodes ensuite.

### 5.10 Variables et scopes

Une seule notation, `$name`, pour toutes les valeurs. Elles sont rangées dans des **scopes**
emboîtés, du plus intérieur au plus extérieur :

| Scope | Contient | Créé |
|---|---|---|
| handler | `$value` | à chaque événement |
| bloc | variables déclarées dans le bloc, variables de boucle | par chaque node et chaque itération de `for` |
| composant | paramètres du composant | par chaque instance |
| layout | variables de niveau fichier de tous les fichiers chargés ensemble | au chargement |
| global | clés de l'objet racine du document de données fourni par l'hôte | à chaque dessin |

**Lecture.** `$name` en lecture (partie droite d'une déclaration, valeur d'une propriété,
argument, condition) est cherché du scope le plus intérieur vers le scope global ; la
première définition trouvée l'emporte. `$bars[$i].label` cherche `bars`, puis lit dans sa
valeur. Si le nom n'est trouvé nulle part, c'est une erreur.

**Écriture.** On lit vers l'extérieur, on écrit sur place :

- `$name = value;` crée la variable dans le scope courant (bloc ou layout), ou y remplace sa
  valeur, jamais dans un scope extérieur ni dans le scope global. Elle masque un même nom
  des scopes extérieurs, y compris du global.

Le fichier n'écrit jamais le scope global : la communication vers l'hôte passe par les actions
(`on click: …`, § 13.4).

```
$x = 10;

Column #main {
    Label { text: "{$x}"; }                // 10
    Column {
        $x = 1;
        if $playing { $x = 2; }            // `if` has no scope: $x of this Column
        Label { text: "{$x}"; }            // 2 if $playing, otherwise 1
        Row { Label { text: "{$x}"; } }    // same: Row sees the Column around it
        Footer { }                         // in this component, $x is 10
    }
    Label { text: "{$x}"; }                // 10: the Column is closed
}
```

**Moment des vérifications.** Les noms déclarés dans les fichiers sont connus au chargement ; le
scope global ne l'est qu'au dessin. Un nom non déclaré dans les fichiers est donc supposé venir
du scope global :

- en **mode strict** (§ 13.1), l'hôte donne ses données au chargement : un nom ou un champ absent y
  est une erreur, comme une faute de frappe (`$gpa` pour `$gap`) ;
- sinon, l'erreur n'apparaît qu'au dessin : le moteur la signale une fois par cause, utilise
  `null` (texte vide, booléen faux, nombre 0) et continue de dessiner.

Règles de portée :

1. **Masquage permis.** La déclaration la plus proche l'emporte, comme en C++ : un paramètre
   `$pad` cache la variable `$pad` du layout, une variable `$tempo` du layout cache le `tempo`
   de l'hôte. Une variable peut être déclarée plusieurs fois dans un bloc (§ 5.9). Restent des
   erreurs : deux déclarations du même nom dans une liste de paramètres, ou au niveau fichier des
   fichiers chargés ensemble.
2. **Un composant ne voit que sa définition.** Son corps voit ses paramètres, ses blocs, le
   scope layout et le scope global, mais **pas** les scopes de l'endroit où il est
   instancié (une variable de boucle `$i` autour de l'instance, par exemple) : il faut les lui
   passer en paramètre.
3. **Un `NodeRef` est écrit en place.** La définition référencée voit les scopes de l'endroit du
   `NodeRef` (par exemple `$i` si le `NodeRef` est dans un `for`), puisque l'arbre obtenu est le
   même que si l'enfant y était écrit (§ 5.8).
4. **Les styles** voient le scope layout et le scope global.

Seules les clés de l'objet racine dont le nom est valide (`[a-z_][A-Za-z0-9_]*`) sont
accessibles directement ; au-delà, `$object["any-key"]`.

Les autres espaces de noms sont séparés des variables, et globaux à l'ensemble des fichiers
chargés : styles, composants, identifiants des nodes de niveau fichier, actions. Un style et une
variable peuvent donc porter le même nom (`small`, `$small`).

### 5.11 Blocs d'état

```
style primary {
    background: primary;
    color: #ffffff;
    :hover { background: #6ea8fe; color: #000000; }
    :pressed { background: #0a58ca; }
}

Button { use primary; background: #e5534b; on click: save(); }
```

Un bloc d'état contient des propriétés et des `use`, appliqués tant que l'état est vrai. Il s'écrit
dans un style, un node, une instance de composant ou un `if`. Toute propriété du node y est permise,
mais ni paramètre de composant, ni handler, ni node, ni autre bloc d'état.

- **`:hover`** : le pointeur est sur le node, ou sur un node qu'il contient. Tous les nodes, de
  celui sous le pointeur à la racine, sont survolés, avec ou sans handler, jusqu'au `Dialog` ou à
  l'`Overlay` qui les contient, sauf un `Tab`, survolé seulement sur sa place dans la barre
  (§ 8.20).
- **`:pressed`** : le bouton gauche est maintenu sur le node, survolé, et le relâchement serait un
  clic pour lui : un seul node, celui qui consomme le clic (§ 12.3). Un `Slider` ou un `Splitter`
  garde les deux états jusqu'au relâchement.
- **`:disabled`** : le node n'est pas `enabled`, ou est dans un tel node (§ 9.12). Il exclut les
  deux autres : un node désactivé n'est ni survolé ni appuyé pour ses blocs d'état.
- **`:checked`** : le `Tab` est celui choisi de son `Tabs` (§ 8.21), le `TreeItem` est sélectionné
  (§ 9.39), la `value` du `Toggle` est `true` (§ 8.23), le `checked` du `MenuItem` est `true`
  (§ 9.7) ; seuls ces quatre types ont cet état. Il va avec les trois autres.
- **`:focus`** : le `TextEdit` a le focus : il est en cours d'édition (§ 8.22) ; seul un `TextEdit`
  a cet état. `:disabled` l'exclut.

Tant que le bouton gauche est maintenu, seuls le node de l'appui, ceux qui le contiennent et ceux
qu'il contient peuvent être survolés.

**L'état gagne.** Les propriétés sont d'abord calculées sans les blocs d'état (§ 5.3) ; celles de
`:hover`, puis celles de `:pressed`, s'appliquent par-dessus, propriété par propriété. `:pressed`
implique `:hover` : ce qu'il n'écrit pas garde la valeur de `:hover`. Dans un état, l'ordre est
celui de § 5.3 : type style, racine du composant, instance, chacun de haut en bas. Le `Button`
ci-dessus est rouge, puis bleu clair avec un texte noir au survol, puis bleu marine avec un texte
noir. Les propriétés de `:disabled` s'appliquent de la même façon, seules. Celles de `:checked`
s'appliquent d'abord, puis celles de `:focus`, puis celles des autres états par-dessus.

Le moteur teste le pointeur sur ce qui est affiché : le layout avec les états de la frame
précédente. Un état qui déplace ou cache son node sous le pointeur le fait donc clignoter ; c'est à
la charge de l'auteur.

Un `Overlay` ou un `Dialog` n'a pas de bloc d'état. Un style qui en a un ne s'utilise pas dans un
bloc d'état. Les deux sont des erreurs au chargement, ou un avertissement au dessin si le nom du
style vient d'une variable : le bloc d'état est ignoré. Un état inconnu est une erreur de syntaxe.
`:checked` dans un autre type que `Tab`, `TreeItem`, `Toggle` et `MenuItem`, `:focus` dans un autre
type que `TextEdit`, sont des erreurs au chargement. Le survol par défaut d'un `Splitter` est
remplacé par un `color` écrit dans un état. Une sortie statique n'a que les états `:disabled` et
`:checked`.

## 6. Valeurs et expressions

### 6.1 Types de valeurs

| Type | Écriture | Exemples |
|---|---|---|
| nombre | entier ou décimal, avec ou sans unité (§ 7.1) | `12`, `-3`, `0.5`, `12px`, `50%` |
| chaîne | `"…"`, interpolation `{…}` | `"{$tempo} BPM"` |
| couleur | `#rrggbb`, `#rrggbbaa`, `rgb(r, g, b)`, `rgb(r, g, b, a)`, couleur du moteur (§ 11.2) | `#4c8df6`, `primary` |
| booléen | `true`, `false` | |
| nul | `null` | |
| image | fichier, `image("path")` | `image("cover.png")` |
| symbole | nom interprété par la propriété (énumération, couleur, police, icône, image…) | `center` |
| liste | plusieurs valeurs séparées par des blancs | `0 12`, `mono bold 11px` |

L'écriture des couleurs est décrite au § 11.1.

`image("path")` désigne un fichier image (§ 11.3). C'est une valeur à part entière, pas une chaîne :
une variable ou un paramètre de composant la porte jusqu'aux propriétés `image` (§ 9.22) et
`background-image` (§ 9.3), les seules qui l'acceptent.

| Forme | Sens |
|---|---|
| `$pad`, `$bar.label`, `$list[2]` | variable déclarée, paramètre ou variable de boucle |
| `$tempo`, `$bars[$i].label` | variable du scope global (non déclarée dans le fichier) |
| `$value` | valeur produite par le widget, dans un handler (§ 12.2) |

Un symbole est vérifié au chargement contre les valeurs permises par la propriété : `color: primry;`
est une erreur, `primry` n'est pas une couleur du moteur.

Les symboles permis par une propriété qui est une énumération (`text-align`, `align`,
`direction`…) sont ses **mots-clés** (keywords) : `left`, `center`, `stretch`… Ce ne sont pas les
mots-clés de la grammaire (§ 3.2), qui sont des noms réservés.

Une variable introuvable, ou un champ absent (`$song.title` sans clé `title`), vaut `null`
(texte vide, booléen faux, nombre 0), avec un diagnostic (§ 5.10), sauf à gauche d'un `??` : une
valeur absente y est attendue (`$x = $x ?? default;`) et ne produit pas de diagnostic, même en mode
strict.

### 6.2 Opérateurs

L'arithmétique et l'expression conditionnelle ne sont permises qu'entre parenthèses (et dans
l'interpolation) : `width: ($pad * 2);`, `padding: 0 ($pad + 4px);`,
`color: ($playing ? primary : muted);`.

| Priorité | Opérateurs | Où |
|---|---|---|
| 1 (forte) | `!` ; `-` unaire | `-` unaire entre parenthèses |
| 2 | `*`, `/` | entre parenthèses |
| 3 | `+`, `-` | entre parenthèses |
| 4 | `==`, `!=`, `<`, `<=`, `>`, `>=` | partout |
| 5 | `&&` | partout |
| 6 | `\|\|` | partout |
| 7 | `??` (valeur de droite si celle de gauche est nulle) | partout |
| 8 (faible) | `cond ? a : b` (`a` si `cond` est vraie, § 5.5, sinon `b`) | entre parenthèses |

- `cond ? a : b` n'évalue que la valeur choisie, une seule de chaque côté. Il s'enchaîne par la
  droite (`($n == 0 ? "none" : $n == 1 ? "one" : "several")`). Les deux valeurs sont vérifiées au
  chargement : symbole, unité, type d'un argument d'action.
- `&&` et `||` s'arrêtent dès que le résultat est connu et donnent un booléen.
- `==` et `!=` comparent valeur, type et unité (`1 == "1"` et `8px == 8` sont faux) ; `<`,
  `<=`, `>`, `>=` ne s'appliquent qu'à deux nombres de même unité ou à deux chaînes (ordre des
  points de code).
- Unités, sans conversion :
  - `+` et `-` : deux nombres de même unité (`($pad + 4px)`, pas `($pad + 4)`) ;
  - `*` : au plus un opérande avec unité, qui donne la sienne au résultat (`($pad * 2)`) ;
  - `/` : un diviseur sans unité garde l'unité du dividende (`($w / 2)`) ; deux nombres de même
    unité donnent un rapport sans unité (`($w / 10px)`) ;
  - `px`, `dpx`, `%` et `em` ne se mélangent jamais.

  Une combinaison interdite est une erreur au chargement quand les unités des deux opérandes y
  sont connues (littéraux, variables déclarées sans dépendance au scope global), un
  avertissement au dessin sinon ; le calcul donne alors 0.
- Une division par zéro donne 0 et un avertissement.
- Pas de concaténation : l'interpolation (`"{$tempo} BPM"`) en tient lieu. Un nombre interpolé
  s'écrit sans zéros inutiles (`120`, `0.5`). Les seules fonctions sont celles des couleurs
  (`lighten`, `darken`, `mix`, `contrast`, § 11.1) ; `image(…)` ne fait que nommer un fichier
  (§ 6.1).

## 7. Mise en page

### 7.1 Unités

| Unité | Sens |
|---|---|
| `px` | pixel logique : 1 pixel à 96 dpi, multiplié par l'échelle et le `zoom` (le `px` de CSS) |
| `dpx` | pixel de la sortie (*device pixel*), indépendant de l'échelle et du `zoom` |
| `%` | pourcentage de la taille intérieure du parent, sur l'axe de la propriété |
| `em` | facteur de la taille de police héritée du parent ; tailles de police seulement |

`px` est l'unité courante : tout ce qui est écrit en `px` grandit avec l'écran et le `zoom`.
`dpx` sert aux traits qui doivent rester fins quelle que soit la densité (bordure de `1dpx`, comme
celles des contrôles d'ImGui).

Une **longueur** porte toujours son unité ; il n'y a pas d'unité par défaut :

- les propriétés de longueur (`width`, `padding`, `gap`, `rounding`, `size`, `font-size`, la taille
  de `font`, l'épaisseur de `border`, `flex-basis`, la base de `flex`…) attendent `px` ou `dpx` ;
  `%` n'est accepté que par `width`, `height`, `min-*`, `max-*`, `flex-basis` et la base de `flex`,
  `em` que par `font-size` et la taille de `font` ;
- seul le littéral `0` se passe d'unité (`margin: 0;`, `border: 0;`) ; une variable qui vaut 0
  en a besoin comme les autres ;
- les nombres purs restent sans unité : `grow`, `flex-grow`, `flex-shrink`, croissance et réduction
  de `flex`, `zoom`, `columns`, `opacity`, `letter-spacing` (em), `stroke` (grille de l'icône),
  `min`, `max`, `step` et `value` d'un `Slider`, arguments de `rgb()`. La quantité de `lighten`,
  `darken` et `mix` est en `%`.

Une variable déclarée n'a pas de type de propriété : `$pad = 8;` est un nombre, valide en
soi, mais `padding: $pad;` est une erreur ; on écrit `$pad = 8px;`. Un nombre lu dans le
scope global (JSON) n'a pas d'unité : il se convertit par multiplication,
`width: ($panel_width * 1px);`. La vérification est faite au chargement quand le type de la valeur y
est connu, au dessin sinon (avertissement, propriété ignorée).

L'échelle (rapport entre la densité de la sortie et 96 dpi) est fournie par l'hôte. Les tailles
de police suivent la même règle, multipliées en plus par le **font scale** de l'hôte
(§ 13.1), qui n'agit pas sur les autres dimensions (agrandissement du texte seul, par exemple
1,15). La taille finale d'une police est arrondie au pixel de sortie :

```
size in pixels = round(written size × font scale × cumulative zoom × scale)
```

Une taille en `em` multiplie la taille écrite héritée du parent (celle de la police par défaut à la
racine), avant
`zoom`, échelle et arrondi, et en garde l'unité : sous `font-size: 10dpx`, `1.5em` vaut `15dpx`.
Les facteurs se multiplient d'un node à ses descendants, mais pas entre les styles d'un même node,
où la dernière valeur écrite l'emporte :

```
Column {
    font: ui 12px;
    Label { text: "Title"; font-size: 1.5em; }   // 18px
    Label { text: "Note"; font: ui 0.75em; }     // 9px
}
```

Comme pour les autres tailles de police, il s'agit de la hauteur de ligne (§ 14.2), pas de l'em
typographique.

### 7.2 Boîte

Chaque node occupe un rectangle. De l'extérieur vers l'intérieur : `margin`, puis le rectangle du
node, dans lequel `padding` délimite la zone des enfants.

La **bordure ne prend pas de place** : elle est dessinée à l'intérieur du rectangle, le long de
son bord, par-dessus le padding (comme un contour intérieur). Le padding se mesure donc depuis le
bord extérieur du node, bordure comprise, et ajouter ou retirer une bordure ne déplace rien.
Quand le contenu doit éviter la bordure, on l'écrit dans le padding (`padding: 0 12px 1px 12px;`
sous une `border-bottom: 1px …;`). C'est un écart volontaire avec CSS : il reproduit le dessin des
contrôles d'ImGui (`frame()`), où le contenu est placé à `pad_x` du bord extérieur.

Le node dessiné à la demande de l'hôte (§ 13.1) occupe exactement le rectangle donné : ses
propres `width`, `height` et `margin` sont ignorés.

### 7.3 Conteneurs

| Type | Rôle | `align` agit sur | `justify` agit sur |
|---|---|---|---|
| `Row` | enfants de gauche à droite | la verticale | l'horizontale |
| `Column` | enfants de haut en bas | l'horizontale | la verticale |
| `Stack` | enfants superposés, placés par `anchor`, `x`, `y` | | |
| `Grid` | cellules de même largeur sur `columns` colonnes | | |
| `Scroll` | zone défilante, un seul enfant | | |
| `Overlay` | superposition modale, un seul enfant, centré (§ 7.7) | | |
| `Dialog` | boîte de dialogue déplaçable, non modale, un seul enfant (§ 7.8) | | |

`align` place les enfants sur l'axe secondaire (dans une `Row`, `align: center;` centre chaque
enfant verticalement) ; `justify` répartit l'espace restant sur l'axe principal.

### 7.4 Calcul flex

Pour `Row` et `Column`, le moteur doit appliquer l'algorithme flex de CSS (CSS Flexible Box
Layout, sans retour à la ligne) : taille de base, répartition de l'espace libre selon la
croissance, réduction selon le facteur de réduction pondéré par la base, bornes min / max avec
gel des éléments bornés et nouvelle répartition. Différence avec CSS : par défaut un node ne
rétrécit pas (`flex: 0 0 auto`).

La taille `auto` d'un node est celle de son contenu : texte mesuré (§ 14.2), somme ou maximum des
enfants selon l'axe, plus `padding` (la bordure ne compte pas, § 7.2). `gap` s'ajoute entre
enfants visibles.

Les positions finales peuvent être fractionnaires ; l'arrondi éventuel au pixel est laissé à la
sortie.

### 7.5 Racine et fenêtre

L'hôte dessine toujours un node **dans un rectangle qu'il fournit** : pour l'écran entier, le
rectangle de la fenêtre (ou de la zone d'affichage), redonné à chaque frame. Ce node est la
racine du dessin ; il occupe exactement ce rectangle (§ 7.2), et toute la mise en page en découle.
Un changement de taille de la fenêtre est donc pris en compte à la frame suivante, sans rien
écrire dans le fichier.

Choix de la racine :

- l'hôte la désigne par son identifiant (`main`), au dessin ou en choisissant un **écran**, gardé
  jusqu'au suivant ;
- s'il n'en désigne pas, la racine est l'**unique node de niveau fichier du fichier principal qui
  n'est pas référencé** (§ 5.8) ; les nodes des fichiers importés ne comptent pas. S'il y en a
  zéro ou plusieurs, c'est une erreur au chargement qui demande de désigner la racine.

L'hôte peut dessiner plusieurs racines dans une même frame (par exemple l'en-tête dans un
rectangle, le reste de l'écran dans un autre), chacune indépendamment.

Une application à plusieurs écrans les décrit donc par plusieurs nodes de niveau fichier, au besoin
dans des fichiers importés, et l'hôte change d'écran dans ses actions. L'écran peut être n'importe
quel node de niveau fichier ; un identifiant inconnu est une erreur et laisse l'écran en place.
Changer d'écran abandonne l'appui, la liste ouverte et la saisie en cours, mais garde les
défilements, les tailles choisies et les places des nodes `Dialog`.

La taille de la fenêtre n'est pas une variable prédéfinie. Si un fichier doit s'adapter à la
largeur (`if ($window.width < 800) { … }`), l'hôte passe cette valeur dans le scope global.

### 7.6 Taille disponible et mesure

La mise en page se fait en deux temps, à chaque frame :

1. **Mesure**, des feuilles vers la racine : chaque node dont une dimension vaut `auto` calcule
   sa taille souhaitée. Il reçoit pour cela les **contraintes** de son parent : largeur et hauteur
   maximales disponibles, éventuellement illimitées (par exemple la hauteur dans une `Column`
   défilante).
2. **Placement**, de la racine vers les feuilles : le parent applique le calcul flex et donne à
   chaque enfant son **rectangle final**, qui peut différer de la taille souhaitée (croissance,
   réduction, bornes min / max, `align: stretch`).

Tout node, type builtin ou widget enregistré, connaît donc la taille disponible pour se dessiner :
c'est son rectangle final. Il doit dessiner dans ce rectangle ; le moteur découpe le dessin d'un
widget enregistré à son rectangle.

### 7.7 Overlay

Un `Overlay` est dessiné par-dessus toute la racine et la rend inerte tant qu'il est ouvert. Il
s'écrit n'importe où dans l'arbre, y compris dans un autre `Overlay`, sauf comme racine ou comme
enfant d'un `Button` (erreur au chargement). Il peut être la racine d'un composant, ou un node
découpé (§ 5.8) ; l'hôte ne peut pas le choisir comme écran.

```
Overlay {
    visible: $confirm_delete;
    on close: cancel_delete();
    Column {
        width: 320px;
        padding: 16px;
        background: control;
        …
    }
}
```

**Ouverture.** Il est ouvert si sa propriété `visible` est vraie et que les nodes qui le
contiennent sont visibles. Le moteur ne l'ouvre ni ne le ferme lui-même : `visible` dépend des
données, que l'hôte change dans ses actions.

**Mise en page.** Un `Overlay` ne compte pas dans son parent : ni taille, ni `gap`, ni cellule, ni
enfant unique d'un `Scroll` ou d'un autre `Overlay`. Il occupe le rectangle de la racine. Son
enfant est centré dans la place que laisse le `padding`, à sa taille (`width`, `height`, `min-*`,
`max-*`, ou celle de son contenu), au plus celle de cette place, `margin` déduites ; ses `%` s'y
rapportent. Un contenu qui peut être trop grand se met dans un `Scroll`. Plus d'un enfant visible
est un avertissement au dessin. Police, couleur, `text-align` et `zoom` sont hérités de l'endroit
où il est écrit.

**Ordre.** Plusieurs `Overlay` peuvent être ouverts : ils se superposent dans l'ordre de lecture du
fichier, pas dans celui d'ouverture. Un `Overlay` imbriqué est devant celui qui le contient, et
disparaît avec lui, sans événement.

**Interaction.** Seul le plus haut réagit : pour le reste, ni souris, ni molette, ni clavier, ni
survol. Quand le plus haut change, l'appui et la saisie en cours sont abandonnés ; les défilements
et les tailles choisies sont gardés. Tant qu'un `Overlay` est ouvert, l'hôte n'interprète pas ses
raccourcis clavier.

**`close`.** L'utilisateur demande la fermeture du plus haut, par Échap ou par un clic commencé et
terminé sur le backdrop (hors de l'enfant) : il reçoit l'événement `close`, et rien d'autre ne se
passe. Échap ferme d'abord un menu contextuel (§ 7.9) ou la liste d'un `Combo`, ou retire le focus
d'un `TextEdit` ; sa répétition est ignorée. Sans `on close`, Échap et le backdrop sont sans effet
et ne vont pas à l'`Overlay` du dessous.

Une sortie statique dessine les `Overlay` ouverts de la même façon.

### 7.8 Dialog

Un `Dialog` est une boîte de dialogue dessinée par-dessus la racine, qui reste active autour de lui.
L'utilisateur le déplace par sa barre de titre, toujours présente. Il s'écrit aux mêmes endroits
qu'un `Overlay` (§ 7.7) : ni comme racine, ni comme écran, ni comme enfant d'un `Button`.

```
Dialog {
    title: "Mixer";
    visible: $mixer_open;
    anchor: top-right;
    x: -16px;
    y: 16px;
    width: 320px;
    on close: close_mixer();
    Slider { value: $volume; on change: set_volume($value); }
}
```

**Ouverture.** Comme un `Overlay` : il est ouvert si sa propriété `visible` est vraie et que les
nodes qui le contiennent sont visibles. Le moteur ne l'ouvre ni ne le ferme lui-même.

**Barre de titre.** Elle montre `title`, vide par défaut, et une croix si le `Dialog` a un
`on close` : un clic sur la croix émet `close`. La croix est l'icône `close` si elle est
enregistrée. La barre de titre suit le `rounding` du `Dialog`.

**Mise en page.** Un `Dialog` ne compte pas dans son parent, comme un `Overlay`. Sa taille est
`width` et `height`, barre de titre comprise, ou celle de son contenu, entre ses bornes `min-*` et
`max-*`, au plus celle de la racine ; ses `%` se rapportent à la racine. Son enfant prend toute la
place sous la barre de titre, à l'intérieur du `padding`. Un contenu qui peut être trop grand se met
dans un `Scroll`. Plus d'un enfant visible est un avertissement au dessin. Police, couleur,
`text-align` et `zoom` sont hérités de l'endroit où il est écrit.

**Place.** Elle s'écrit par `anchor` (`center` par défaut), `x` et `y`, comme sur un enfant de
`Stack`, dans le rectangle de la racine. Un déplacement par l'utilisateur s'y ajoute : le `Dialog`
suit donc son `anchor` quand la racine change de taille. Le déplacement est gardé quand le `Dialog`
se ferme, et oublié quand `anchor`, `x` ou `y` changent. Un `Dialog` reste toujours entièrement
dans la racine.

**Ordre.** Plusieurs `Dialog` peuvent être ouverts. Ils se superposent dans l'ordre de lecture du
fichier ; ensuite, un appui dans un `Dialog`, ou son ouverture, le met devant. Un `Dialog` imbriqué
est devant celui qui le contient, passe devant avec lui, et disparaît avec lui, sans événement.

**Avec un `Overlay`.** Un `Overlay` est devant les nodes `Dialog` qui ne sont pas écrits dans lui,
et les rend inertes. Un `Dialog` écrit dans un `Overlay` est devant lui et réagit avec lui : c'est
une boîte de dialogue modale déplaçable. Un clic dedans n'est pas un clic sur le backdrop.

**Interaction.** Le `Dialog` le plus en avant sous le pointeur prend la souris et la molette, même
là où rien n'y réagit. Il ne prend pas le clavier, et Échap ne le concerne pas : l'hôte garde ses
raccourcis clavier, sauf pendant une saisie.

Une sortie statique dessine les nodes `Dialog` ouverts à leur place écrite, dans l'ordre de lecture.

### 7.9 Menu contextuel

Un `ContextMenu` est une liste de choix qui s'ouvre par un clic sur le node dans lequel il est
écrit, son **parent** : le clic droit par défaut, le clic gauche avec `open-on: click`, pour un
bouton « ⋮ ». Le moteur le garde ouvert, ou l'hôte avec `open`. Il contient des nodes `MenuItem`,
qui émettent `click`, des nodes `Separator`, et des nodes `Menu`, qui ouvrent un sous-menu.

```
for $track, $i in $tracks {
    Row {
        Label { text: $track.name; }
        ContextMenu {
            MenuItem { text: "Rename"; icon: edit; on click: rename_track($i); }
            MenuItem { text: "Duplicate"; shortcut: "Ctrl+D"; on click: duplicate_track($i); }
            Separator { }
            Menu {
                text: "Move to";
                for $group, $g in $groups {
                    MenuItem { text: $group.name; on click: move_track($i, $g); }
                }
            }
            if $track.removable {
                MenuItem { text: "Remove"; on click: remove_track($i); }
            }
        }
    }
}
```

**Place dans le fichier.** Un `ContextMenu` s'écrit dans tout node sauf un `Overlay`, un `Dialog`,
un `MenuItem` ou un `Menu` ; pas comme racine ni comme écran. Il peut être la racine d'un composant,
ou un node découpé (§ 5.8), comme un `Overlay`. Il ne compte pas dans son parent : ni taille, ni
`gap`, ni cellule, ni enfant unique d'un `Scroll`. Deux `ContextMenu` dans le même node sont une
erreur au chargement ; avec des `if`, deux à la fois sont un avertissement au dessin, et le premier
est utilisé. Un node peut avoir à la fois un `ContextMenu` et un handler du clic qui l'ouvre : le
clic émet `click` ou `right-click`, puis ouvre le menu.

**Contenu.** Un `ContextMenu` et un `Menu` ne contiennent que des nodes `MenuItem`, `Menu` et
`Separator`, directement, par des `if` et des `for`, ou comme racine d'un composant ; tout autre
node est une erreur au chargement. Un `Separator` y est horizontal, en travers du menu, dans son
`padding`. Les nodes invisibles ne prennent pas de place. Un `Menu` sans enfant visible n'ouvre
rien. Un `MenuItem` ou un `Menu` ne s'écrit que dans un `ContextMenu` ou un `Menu`, et un `MenuItem`
n'a pas d'enfant : sinon, c'est une erreur au chargement.

**Ouverture.** Le clic remonte du node sous le pointeur jusqu'au premier qui le consomme (§ 12.3) :
un node qui a un `ContextMenu` consomme le clic qui l'ouvre, le droit par défaut, le gauche avec
`open-on: click` (§ 9.33), et son menu s'ouvre au relâchement du bouton. Un `Button` ou un contrôle
consomme tous les clics : le menu d'un node qui le contient ne s'ouvre pas sur lui, il s'écrit dans
le `Button` lui-même. Un `Button` dont le `ContextMenu` a `open-on: click` est un bouton « ⋮ » :
son `click`, puis son menu.

```
Button {
    icon: more;
    ContextMenu {
        open-on: click;
        MenuItem { text: "Rename"; on click: rename_track($i); }
        MenuItem { text: "Remove"; on click: remove_track($i); }
    }
}
```

**État ouvert.** Sans `open`, ou avec `null`, le moteur garde l'état ouvert : il ouvre le menu après
le clic, le ferme, et signale chaque changement par `change`, `$value` `true` à l'ouverture et
`false` à la fermeture. Avec `open` (§ 9.33), l'hôte le garde, comme pour un `TreeItem` : le clic
émet seulement `change` (`true`), un choix, Échap ou un appui dehors émettent seulement `change`
(`false`), et le menu s'ouvre quand `open` devient `true`, se ferme quand il devient `false`. L'hôte
peut ainsi l'ouvrir depuis n'importe quoi : un raccourci, un autre bouton, une action.

```
Button {
    text: "Actions";
    ContextMenu {
        open-on: click;
        open: $actions_open;
        on change: set_actions_open($value);
        MenuItem { text: "Export"; on click: export(); }
    }
}
```

Un seul menu est ouvert à la fois : celui que l'hôte ouvre prend la place de celui ouvert par le
moteur, qui se ferme ; si plusieurs `open` sont `true`, le premier dans l'ordre de l'arbre est
ouvert. Un parent désactivé n'ouvre pas de menu, même avec `open`.

**Contenu évalué à l'ouverture.** Le menu s'ouvre à la frame qui suit le clic, après les actions des
événements de cette frame (§ 12.4) : il voit donc les données changées par le `click` ou le
`right-click` de son parent, ou par l'action qui écrit `open`. Le moteur évalue alors son contenu : `if`, `for`, `visible`,
textes, styles et arguments des handlers. Ce contenu ne change plus jusqu'à la fermeture du menu,
même si les données changent : une action reçoit les valeurs du moment de l'ouverture, celles de
l'élément sur lequel l'utilisateur a cliqué.

**Place.** Un menu ouvert par un clic droit a son coin haut gauche au pointeur, comme celui que
l'hôte ouvre à la frame qui suit le clic droit qui l'a demandé. Un autre, ouvert par un clic gauche
ou par l'hôte, l'a au coin bas gauche de son parent. Il passe à gauche, son bord droit sur celui du
parent ou sur le pointeur, s'il dépasse la racine à droite, et au-dessus du parent ou du pointeur
s'il ne tient pas en dessous et qu'il y a plus de place au-dessus. Il reste toujours entièrement
dans la racine. Un sous-menu s'ouvre à droite de la ligne de son
`Menu`, son premier élément à la hauteur de cette ligne, ou à gauche s'il dépasse la racine ; il est
décalé verticalement pour rester dans la racine. Un menu plus haut que la racine garde autant de
lignes entières qu'il en tient et défile : molette sur le menu, barre verticale.

**Taille.** La largeur d'un menu est celle de sa ligne la plus large, entre les `min-width` et
`max-width` du `ContextMenu`, au plus celle de la racine ; un texte plus long est tronqué avec
« … ». Une ligne a, de gauche à droite : une colonne d'icônes si l'un des éléments de ce menu a une
`icon`, le `text`, le `shortcut` aligné à droite, et un chevron pour un `Menu`. Sa hauteur est la
`height` de l'élément. Les `px` et la police suivent le `zoom` du parent.

**Interaction.** Les menus ouverts sont devant tout : racine, `Dialog`, `Overlay`. Ils prennent le
pointeur, la molette et le clavier : aucun node n'a d'état, aucune infobulle n'apparaît, et l'hôte
n'interprète pas ses raccourcis clavier.

- L'élément sous le pointeur est **en surbrillance**. Sur un `Menu`, son sous-menu s'ouvre, et les
  sous-menus des autres éléments du même menu se ferment. Un pointeur qui quitte les menus ne change
  rien.
- Un clic (bouton gauche relâché sur l'élément qui a reçu l'appui) sur un `MenuItem` émet son
  `click`, puis ferme tous les menus. Un clic sur un `Menu` ouvre son sous-menu ; sur un `Separator`
  ou dans le `padding`, rien ne se passe.
- Un appui de n'importe quel bouton hors des menus les ferme tous, et ne va pas plus loin : ce n'est
  ni un clic ni un appui pour le node sous le pointeur, et un clic n'ouvre pas d'autre menu.
- Échap ferme le menu le plus profond ; sa répétition est ignorée.
- Un `MenuItem` ou un `Menu` désactivé (§ 9.12) n'est ni en surbrillance ni choisi, et n'ouvre pas
  de sous-menu ; sur lui, les sous-menus des autres éléments du même menu se ferment. Un parent
  désactivé n'ouvre pas de menu.
- Les menus se ferment quand la racine change de taille ou quand l'écran change. Celui que garde
  l'hôte se rouvre à la frame suivante, contre la nouvelle place de son parent, tant que son `open`
  est `true`.

Ici, fermer le menu, c'est le fermer avec `change` (`false`) sans `open`, et seulement émettre
`change` (`false`) avec ; un changement d'écran n'émet rien.

Une sortie statique ne dessine pas de menu contextuel (§ 14.3).

## 8. Widgets

Le moteur doit fournir les types suivants ; l'hôte peut en enregistrer d'autres (§ 13.5).

| Type | § | Rôle | Événements, en plus des clics |
|---|---|---|---|
| `Button` | [§ 8.1](#81-button) | bouton, avec texte, icône ou enfants | |
| `Column` | [§ 8.2](#82-column) | enfants de haut en bas | |
| `Combo` | [§ 8.3](#83-combo) | liste déroulante | `change` |
| `ContextMenu` | [§ 8.4](#84-contextmenu) | menu ouvert par un clic sur son parent | `change` |
| `Dialog` | [§ 8.5](#85-dialog) | boîte de dialogue déplaçable | `close` |
| `Grid` | [§ 8.6](#86-grid) | cellules de même taille | |
| `Icon` | [§ 8.7](#87-icon) | icône vectorielle enregistrée | |
| `Image` | [§ 8.8](#88-image) | image, d'un fichier ou de l'hôte | |
| `Label` | [§ 8.9](#89-label) | texte | |
| `Menu` | [§ 8.10](#810-menu) | élément d'un menu qui ouvre un sous-menu | |
| `MenuItem` | [§ 8.11](#811-menuitem) | choix d'un menu | `click` seulement |
| `Overlay` | [§ 8.12](#812-overlay) | superposition modale | `close` |
| `Row` | [§ 8.13](#813-row) | enfants de gauche à droite | |
| `Scroll` | [§ 8.14](#814-scroll) | zone défilante | |
| `Separator` | [§ 8.15](#815-separator) | trait horizontal ou vertical | |
| `Slider` | [§ 8.16](#816-slider) | curseur | `change`, `release` |
| `Spacer` | [§ 8.17](#817-spacer) | espace vide | |
| `Splitter` | [§ 8.18](#818-splitter) | trait à glisser pour redimensionner un node | `change` |
| `Stack` | [§ 8.19](#819-stack) | enfants superposés | |
| `Tab` | [§ 8.20](#820-tab) | onglet d'un `Tabs` : titre et page | |
| `Tabs` | [§ 8.21](#821-tabs) | onglets | `change` |
| `TextEdit` | [§ 8.22](#822-textedit) | saisie de texte | `change`, `submit` |
| `Toggle` | [§ 8.23](#823-toggle) | case à cocher | `change` |
| `Tooltip` | [§ 8.24](#824-tooltip) | apparence des infobulles, type style seulement | |
| `Tree` | [§ 8.25](#825-tree) | arbre d'éléments | |
| `TreeItem` | [§ 8.26](#826-treeitem) | élément d'un `Tree` : sa ligne, puis ses sous-éléments | `change` |

D'autres types de base s'ajouteront si le langage fait ses preuves.

Chaque section donne les propriétés du type, puis ses événements ; leurs fallbacks, les valeurs
prises quand rien ne les écrit, sont au § 10. Beaucoup de propriétés sont communes : elles sont
réunies en trois **groupes**, qu'une section ne fait que nommer.

| Groupe | Propriétés | § |
|---|---|---|
| mise en page | `width`, `height` | [§ 9.53](#953-width-height) |
| | `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| | `flex` | [§ 9.14](#914-flex) |
| | `grow`, `flex-grow` | [§ 9.19](#919-grow-flex-grow) |
| | `flex-shrink` | [§ 9.16](#916-flex-shrink) |
| | `flex-basis` | [§ 9.15](#915-flex-basis) |
| | `margin`, `margin-*` | [§ 9.27](#927-margin-margin-) |
| | `visible` | [§ 9.52](#952-visible) |
| | `enabled` | [§ 9.12](#912-enabled) |
| | `zoom` | [§ 9.55](#955-zoom) |
| | `anchor` | [§ 9.2](#92-anchor) |
| | `x`, `y` | [§ 9.54](#954-x-y) |
| texte | `font`, `font-name`, `font-size`, `font-style`, `font-weight` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) |
| | `color` | [§ 9.8](#98-color) |
| | `text-align` | [§ 9.45](#945-text-align) |
| décor | `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| | `background`, `background-*` | [§ 9.3](#93-background-background-) |
| | `border`, `border-*` | [§ 9.4](#94-border-border-) |
| | `rounding` | [§ 9.38](#938-rounding) |

`padding-*` désigne les quatre côtés (`padding-top`, `padding-right`, `padding-bottom`,
`padding-left`), de même que `margin-*` et `border-*` ; `min-*` et `max-*` désignent `min-width`,
`max-width`, `min-height` et `max-height`. Tous les types acceptent le groupe texte, même ceux qui
ne dessinent pas de texte : leurs descendants en héritent.

Tous les types, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem` et `Tooltip`, ont aussi
les événements `click`, `right-click` et `double-click`, sans valeur (§ 12). La colonne « Paramètre
C++ » donne le type du paramètre d'une action C++ qui reçoit `$value` (§ 12.2).

Les mêmes types acceptent aussi `tooltip` (§ 9.50), un texte montré quand le pointeur reste sur le
node (§ 8.24). Avec `markup` (§ 9.28), ses balises sont lues, comme celles d'un `text`.

Les **blocs d'état** (§ 5.11), ou pseudo-classes, changent les propriétés d'un node selon le
pointeur. Chaque section rappelle ceux que son type supporte :

| Types | `:hover` | `:pressed` | `:disabled` | `:checked` |
|---|---|---|---|---|
| `Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`, `Splitter` | oui | oui, toujours | oui | non |
| `Tab` | oui, sur sa place dans la barre | oui, toujours | oui | oui, l'onglet choisi |
| `TreeItem` | oui, sur sa ligne | oui, toujours | oui | oui, avec `selected` |
| tous les autres, sauf ceux ci-dessous | oui | seulement avec un `on click` sur le node | oui | non |
| `Menu`, `MenuItem` | oui, en surbrillance (§ 7.9) | non | oui | non |
| `Overlay`, `Dialog`, `ContextMenu`, `Tooltip` | non | non | non | non |

Toutes les propriétés du type y sont permises. `Toggle`, `Combo` et `Slider` n'ont pas de
`background`, et `Toggle` pas de `border` : un état change surtout leur `color`, leur police, la
`border` des deux autres et la `box-color` d'un `Toggle`. Tant que la liste d'un `Combo` ou un menu
contextuel est ouvert, aucun node de la racine, d'un `Dialog` ou d'un `Overlay` n'a d'état. Une
sortie statique n'a que les états `:disabled` et `:checked`.

La ligne **Couleurs** d'un widget donne les couleurs du moteur qu'utilisent ses fallbacks et son
dessin (§ 11.2) ; `color` y désigne sa couleur de texte, héritée.

Les illustrations sont des sorties SVG statiques du moteur, avec l'hôte de démonstration. Sous
chacune, un bloc replié donne le fichier `.layout` entier qui la dessine. Ils importent tous
`shared/doc.layout`, qui contient leurs styles communs et le composant `Item` (les boîtes de
couleur) :

<details>
<summary><code>images/shared/doc.layout</code></summary>

```
// Styles and components of the illustrations of docs/language.md.

import "../../../examples/shared/colors.layout";

style Label {
    font: ui 12px;
}

// Whole image, line of several cells, cell: caption and frame.
style page {
    padding: 16px;
    gap: 16px;
}
style line {
    flex: 1 1 0;
    gap: 16px;
}
style cell {
    flex: 1 1 0;
    gap: 6px;
}

// Text of the property shown, above its frame.
style caption {
    font: ui 11px;
    color: muted;
}

// Parent of the nodes shown.
style frame {
    flex: 1 1 0;
    background: $panel;
    border: 1px border;
    rounding: 4px;
    padding: 8px;
}

style centered {
    align: center;
    justify: center;
}

// Node of a fixed size, with a text.
style box {
    width: 100px;
    height: 44px;
    use centered;
}

// Node of the size of its text.
component Item($text, $tint) {
    Row {
        padding: 6px 10px;
        rounding: 3px;
        background: ($tint ?? $blue);
        use centered;
        Label { text: $text; color: $white; }
    }
}
```

</details>

Un exemple avec tous les contrôles est dans [08-controls.layout](../examples/08-controls.layout).

### 8.1 `Button`

Bouton avec un texte, une icône, ou des enfants placés comme dans une `Row`, centrés verticalement.

![Button](images/widget-button.svg)

<details>
<summary><code>images/widget-button.layout</code></summary>

```
// 640x110: Button
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Row {
            use frame centered;
            Button { text: "Save"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon"; }
        Row {
            use frame centered;
            Button { icon: play; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon and text"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "other appearance"; }
        Row {
            use frame centered;
            Button { text: "Save"; background: $blue; border: 1dpx $blue; color: $white; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "children"; }
        Row {
            use frame centered;
            Button {
                height: 40px;
                Column {
                    align: center;
                    Label { text: "Count-in"; font: ui 9px; }
                    Label { text: "2"; }
                }
            }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `icon-size` | [§ 9.21](#921-icon-size) |
| `gap` | [§ 9.18](#918-gap) |
| `content-align` | [§ 9.10](#910-content-align) |
| `height` | [§ 9.53](#953-width-height) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |

**Groupes** : mise en page, texte (hérité par les enfants), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`. Sans bloc d'état, son apparence ne change pas.

**Couleurs** : fond `control`, bordure `border` ; texte et icône `color`.

Les autres apparences sont des styles nommés (§ 5.3), et l'apparence au survol ou à l'appui, des
blocs d'état (§ 5.11) :

```
style primary {
    background: primary;
    border: 1dpx primary;
    color: #ffffff;
}

Button { text: "Cancel"; }
Button { text: "Save"; use primary; }
```

### 8.2 `Column`

Place ses enfants de haut en bas, avec le calcul flex (§ 7.4).

![Column](images/widget-column.svg)

<details>
<summary><code>images/widget-column.layout</code></summary>

```
// 640x190: Column
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Column {{ gap: 8px; }}"; }
        Column {
            use frame;
            gap: 8px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Column {{ gap: 8px; align: start; }}"; }
        Column {
            use frame;
            gap: 8px;
            align: start;
            Item { text: "A"; }
            Item { text: "B, wider"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |
| `align` | [§ 9.1](#91-align) |
| `justify` | [§ 9.24](#924-justify) |

**Groupes** : mise en page, texte (hérité par les enfants), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

### 8.3 `Combo`

Liste déroulante. Elle dessine sa bordure, la valeur choisie, tronquée, et un chevron ; la liste
ouverte est dessinée en superposition. Un clic ouvre la liste ; un clic ailleurs ou Échap la ferme.

![Combo](images/widget-combo.svg)

<details>
<summary><code>images/widget-combo.layout</code></summary>

```
// 640x100: Combo
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 0; width: 120px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 2;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 2; width: 120px; }
        }
    }
}
```

</details>

<details>
<summary><code>images/widget-combo.json</code></summary>

```
{
    "keys": ["C major", "F major", "G major"]
}
```

</details>

| Propriété | § |
|---|---|
| `items` | [§ 9.23](#923-items) |
| `markup` | [§ 9.28](#928-markup) |
| `value` | [§ 9.51](#951-value) |
| `height` | [§ 9.53](#953-width-height) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groupes** : mise en page, texte.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | choix dans la liste | index choisi, entier | type entier, ou flottant |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`. Aucun état tant que la liste est ouverte.

**Couleurs** : fond `control`, bordure `border`, flèche `muted`, texte `color`. Liste ouverte :
fond `control`, bordure celle du `border-top` du `Combo`, élément survolé `border`, élément
choisi `border` à 50 %.

`value` est l'index de l'élément affiché, ramené dans les bornes de `items`, avec un
avertissement. Le `padding` décale aussi les lignes de la liste ouverte, à l'horizontale.

La liste reste dans la racine. Elle s'ouvre sous le `Combo`, ou au-dessus si toutes ses lignes ne
tiennent pas en dessous et qu'il y a plus de place au-dessus. De ce côté, elle garde autant de
lignes entières qu'il en tient, une au moins, et défile : molette sur la liste, barre verticale.
Elle s'ouvre avec l'élément choisi au milieu des lignes visibles.

### 8.4 `ContextMenu`

Menu ouvert par un clic sur son parent, droit par défaut, gauche avec `open-on: click`, gardé ouvert
par le moteur, ou par l'hôte avec `open` ; avec des nodes `MenuItem`, `Menu` et `Separator` : voir
§ 7.9. Une sortie statique ne le dessine pas : cette section n'a pas
d'illustration.

```
style ContextMenu {
    min-width: 160px;
    padding: 6px;
}

Row {
    Label { text: $clip.name; }
    ContextMenu {
        MenuItem { text: "Cut"; shortcut: "Ctrl+X"; on click: cut_clip($clip.id); }
        MenuItem { text: "Copy"; shortcut: "Ctrl+C"; on click: copy_clip($clip.id); }
    }
}
```

| Propriété | § |
|---|---|
| `open-on` | [§ 9.33](#933-open-open-on) |
| `open` | [§ 9.33](#933-open-open-on) |
| `min-width`, `max-width` | [§ 9.30](#930-min--max-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groupes** : texte (hérité par les éléments). Les autres propriétés du groupe mise en page sont des
erreurs au chargement.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | menu ouvert ou fermé par le moteur, demandé ou fermeture demandée avec `open` | nouvel état ouvert, booléen | `bool` |

Pas de clic, pas de `tooltip`.

**Blocs d'état** : aucun (erreur au chargement).

**Couleurs** : fond `control`, bordure `border`.

**Fallbacks** : `open-on` `right-click`, `open` `null`, `background` `control`, `border`
`1dpx border`, `rounding` `4px`, `padding` `4px`, `min-width` `0`, `max-width` `null` ; le groupe
texte est `default`, celui de la racine virtuelle,
comme pour un contrôle : un menu ne prend pas la police du node dans lequel il est écrit.

Les sous-menus de ses nodes `Menu` ont ses `background`, `border`, `rounding`, `padding`,
`min-width` et `max-width`.

### 8.5 `Dialog`

Boîte de dialogue déplaçable, non modale, avec un seul enfant : voir § 7.8.

![Dialog](images/widget-dialog.svg)

<details>
<summary><code>images/widget-dialog.layout</code></summary>

```
// 640x220: Dialog
import "shared/doc.layout";

Column #main {
    padding: 16px;
    gap: 8px;
    Label { text: "The screen behind stays active."; }
    Row {
        gap: 8px;
        Item { text: "A"; }
        Item { text: "B"; tint: $teal; }
        Item { text: "C"; tint: $violet; }
    }
    Dialog {
        title: "Mixer";
        width: 260px;
        on close: click();
        Column {
            gap: 8px;
            Slider { min: 0; max: 100; value: 70; }
            Toggle { text: "Mute"; value: false; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `title` | [§ 9.48](#948-title) |
| `title-background` | [§ 9.49](#949-title-background) |
| `anchor` | [§ 9.2](#92-anchor) |
| `x`, `y` | [§ 9.54](#954-x-y) |
| `width`, `height` | [§ 9.53](#953-width-height) |
| `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `zoom` | [§ 9.55](#955-zoom) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groupes** : texte (hérité par l'enfant). `padding` est celui du contenu. `flex`, `grow`, `margin`
et leurs variantes, qui seraient sans effet, sont des erreurs au chargement.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `close` | clic sur la croix de la barre de titre | | |

**Blocs d'état** : aucun (erreur au chargement).

**Couleurs** : fond `background`, barre de titre `control`, bordure et trait sous la barre
`border`, croix `muted`, titre `color`.

Le trait sous la barre de titre a la couleur et l'épaisseur du `border-top` du `Dialog`.

### 8.6 `Grid`

Place ses enfants dans des cellules de même taille, ligne par ligne. Sa largeur `auto` est toute la
largeur disponible. Un enfant remplit sa cellule moins sa `margin` : ses propres `width`, `height`
et bornes sont sans effet.

![Grid](images/widget-grid.svg)

<details>
<summary><code>images/widget-grid.layout</code></summary>

```
// 640x160: Grid
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Grid {{ columns: 4; cell-height: 40px; gap: 8px; }}"; }
        Grid {
            use frame;
            columns: 4;
            cell-height: 40px;
            gap: 8px;
            Item { text: "1"; tint: $blue; }
            Item { text: "2"; tint: $teal; }
            Item { text: "3"; tint: $violet; }
            Item { text: "4"; tint: $blue; }
            Item { text: "5"; tint: $teal; }
            Item { text: "6"; tint: $violet; }
            Item { text: "7"; tint: $blue; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `columns` | [§ 9.9](#99-columns) |
| `cell-height` | [§ 9.6](#96-cell-height) |
| `gap` | [§ 9.18](#918-gap) |

**Groupes** : mise en page, texte (hérité par les enfants), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

Un enfant invisible ne prend pas de cellule : les suivants avancent d'une cellule.

### 8.7 `Icon`

Icône vectorielle enregistrée par l'hôte (§ 13.2), dessinée avec la couleur de texte.

![Icon](images/widget-icon.svg)

<details>
<summary><code>images/widget-icon.layout</code></summary>

```
// 640x100: Icon
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icons registered by the host"; }
        Row {
            use frame;
            gap: 16px;
            align: center;
            justify: center;
            Icon { icon: play; size: 24px; }
            Icon { icon: pause; size: 24px; }
            Icon { icon: stop; size: 24px; }
            Icon { icon: plus; size: 24px; }
            Icon { icon: close; size: 24px; }
            Icon { icon: search; size: 24px; }
            Icon { icon: star; size: 24px; }
            Icon { icon: home; size: 24px; }
            Icon { icon: music; size: 24px; }
            Icon { icon: bell; size: 24px; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `icon` | [§ 9.20](#920-icon) |
| `size` | [§ 9.41](#941-size) |
| `stroke` | [§ 9.43](#943-stroke) |
| `opacity` | [§ 9.32](#932-opacity) |

**Groupes** : mise en page ; du texte, seulement `color`.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : traits et formes `color`.

### 8.8 `Image`

Image en pixels, d'un fichier ou chargée par l'hôte (§ 11.3), dessinée avec ses propres couleurs.

![Image](images/widget-image.svg)

<details>
<summary><code>images/widget-image.layout</code></summary>

```
// 640x150: Image
import "shared/doc.layout";

$landscape = image("shared/landscape.png");
$logo = image("shared/logo.png");

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "image: $logo;"; }
        Row {
            use frame centered;
            Image { image: $logo; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "height: 80px;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 12px;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; rounding: 12px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.4;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; opacity: 0.4; }
        }
    }
}
```

</details>

```
$logo = image("images/logo.png");

Image { image: $logo; width: 120px; }                       // file, height from the proportions
Image { image: placeholder; }                               // loaded by the host, natural size
Image { image: $track.cover; width: 48px; height: 48px; }   // name read from the data
```

| Propriété | § |
|---|---|
| `image` | [§ 9.22](#922-image) |
| `fit` | [§ 9.13](#913-fit) |
| `rounding` | [§ 9.38](#938-rounding) |
| `opacity` | [§ 9.32](#932-opacity) |

- **Taille naturelle** : un pixel de l'image vaut `1px`, multiplié par l'échelle et le `zoom`.
- **Taille `auto`** : la taille naturelle quand `width` et `height` sont toutes deux `auto`. Quand
  une seule est écrite, l'autre suit les proportions de l'image. Les bornes `min-*` et `max-*`
  s'appliquent ensuite, chacune sur son axe.
- Le rectangle final peut avoir d'autres proportions (deux tailles écrites, `grow`,
  `align: stretch`) : `fit` y place l'image.
- Sans image (`null`, ou un nom inconnu lu dans les données), rien n'est dessiné et la taille `auto`
  est 0.

Une `Image` n'a ni enfants, ni fond, ni bordure : un `Row` autour d'elle les donne.

**Groupes** : mise en page.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : aucune.

### 8.9 `Label`

Texte sur une ou plusieurs lignes, une par `\n`, sans retour automatique. Sa taille `auto` est
celle de sa plus longue ligne par le nombre de lignes ; le bloc des lignes est centré
verticalement dans son rectangle, et chaque ligne est alignée par `text-align` et coupée par
`overflow` pour son compte. Avec `markup`, des balises dans le texte changent la police, la couleur
ou le cadre d'une partie du texte (§ 9.28).

![Label](images/widget-label.svg)

<details>
<summary><code>images/widget-label.layout</code></summary>

```
// 640x100: Label
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text too long"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text too long for its width is truncated"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "font, color"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; font: ui 20px; color: $amber; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `overflow` | [§ 9.35](#935-overflow) |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) |
| `opacity` | [§ 9.32](#932-opacity) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |

**Groupes** : mise en page, texte.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : texte `color`.

### 8.10 `Menu`

Élément d'un `ContextMenu`, ou d'un autre `Menu`, qui ouvre un sous-menu fait de ses enfants : voir
§ 7.9. Sa ligne montre son `icon`, son `text` et un chevron.

```
Menu {
    text: "Quantize";
    icon: grid;
    MenuItem { text: "1/8"; on click: quantize(8); }
    MenuItem { text: "1/16"; on click: quantize(16); }
}
```

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `height` | [§ 9.53](#953-width-height) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |

**Groupes** : texte (hérité par ses enfants).

Pas d'événement, pas de `tooltip` : un clic sur lui ouvre son sous-menu.

**Blocs d'état** : `:hover`, tant qu'il est en surbrillance, sous-menu ouvert compris (§ 7.9) ; pas
de `:pressed`.

**Couleurs** : fond en surbrillance `border`, chevron `muted`, texte et icône `color`.

**Fallbacks** : `text` `""`, `icon` `null`, `height` `24px`, `visible` `true`, `padding` `0 8px`,
`rounding` `3px`, `background` transparent ; le groupe texte est `inherited`.

En surbrillance, il a le fond `border`, sauf si un bloc `:hover` écrit son `background`. L'icône
est un carré de `font-size`, dessiné avec `color`.

### 8.11 `MenuItem`

Choix d'un `ContextMenu` ou d'un `Menu` : un clic sur lui émet `click` et ferme les menus (§ 7.9).
Sa ligne montre son `icon` ou sa coche (`checked`), son `text` et son `shortcut`.

```
MenuItem { text: "Save"; icon: save; shortcut: "Ctrl+S"; on click: save(); }
```

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `shortcut` | [§ 9.40](#940-shortcut) |
| `checked` | [§ 9.7](#97-checked) |
| `height` | [§ 9.53](#953-width-height) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |

**Groupes** : texte.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `click` | clic sur l'élément | | |

Pas de `right-click`, pas de `double-click`, pas de `tooltip`. Les arguments du handler sont ceux
évalués à l'ouverture du menu (§ 7.9).

**Blocs d'état** : `:hover`, tant qu'il est en surbrillance (§ 7.9) ; `:checked`, tant que son
`checked` est `true` ; pas de `:pressed`.

**Couleurs** : fond en surbrillance `border`, raccourci `muted`, texte, icône et coche `color`.

**Fallbacks** : `text` `""`, `icon` `null`, `shortcut` `""`, `checked` `null`, `height` `24px`,
`visible` `true`, `padding` `0 8px`, `rounding` `3px`, `background` transparent ; le groupe texte
est `inherited`.

En surbrillance, il a le fond `border`, sauf si un bloc `:hover` écrit son `background`. L'icône
est un carré de `font-size`, dessiné avec `color`.

### 8.12 `Overlay`

Superposition modale de toute la racine, avec un seul enfant centré : voir § 7.7.

![Overlay](images/widget-overlay.svg)

<details>
<summary><code>images/widget-overlay.layout</code></summary>

```
// 640x220: Overlay
import "shared/doc.layout";

Column #main {
    padding: 16px;
    gap: 8px;
    Label { text: "The screen behind is veiled and inert."; }
    Row {
        gap: 8px;
        Item { text: "A"; }
        Item { text: "B"; tint: $teal; }
        Item { text: "C"; tint: $violet; }
    }
    Overlay {
        Column {
            width: 260px;
            padding: 16px;
            gap: 16px;
            background: $panel;
            border: 1px border;
            rounding: 8px;
            Label { text: "Delete this song?"; }
            Row {
                gap: 8px;
                justify: end;
                Button { text: "Cancel"; }
                Button { text: "Delete"; background: $red; color: $white; }
            }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `zoom` | [§ 9.55](#955-zoom) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groupes** : texte (hérité par l'enfant). Les autres propriétés, qui seraient sans effet, sont des
erreurs au chargement : elles s'écrivent sur l'enfant.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `close` | Échap, ou clic sur le backdrop | | |

**Blocs d'état** : aucun (erreur au chargement).

### 8.13 `Row`

Place ses enfants de gauche à droite, avec le calcul flex (§ 7.4).

![Row](images/widget-row.svg)

<details>
<summary><code>images/widget-row.layout</code></summary>

```
// 640x110: Row
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Row {{ gap: 8px; align: center; }}"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 40px; }
            Item { text: "grow: 1;"; tint: $violet; grow: 1; }
            Item { text: "C"; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |
| `align` | [§ 9.1](#91-align) |
| `justify` | [§ 9.24](#924-justify) |

**Groupes** : mise en page, texte (hérité par les enfants), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

### 8.14 `Scroll`

Zone défilante, avec un seul enfant. Sur un axe défilant, l'enfant a la taille de son contenu, ou
toute la place s'il est plus petit ; sur l'autre, toute la place.

![Scroll](images/widget-scroll.svg)

<details>
<summary><code>images/widget-scroll.layout</code></summary>

```
// 640x160: Scroll
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "direction: vertical;"; }
        Scroll {
            use frame;
            Column {
                gap: 6px;
                Item { text: "line 1"; tint: $blue; }
                Item { text: "line 2"; tint: $teal; }
                Item { text: "line 3"; tint: $violet; }
                Item { text: "line 4"; tint: $blue; }
                Item { text: "line 5"; tint: $teal; }
                Item { text: "line 6"; tint: $violet; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: horizontal;"; }
        Scroll {
            use frame;
            direction: horizontal;
            Row {
                gap: 6px;
                align: start;
                Item { text: "column 1"; tint: $blue; }
                Item { text: "column 2"; tint: $teal; }
                Item { text: "column 3"; tint: $violet; }
                Item { text: "column 4"; tint: $blue; }
                Item { text: "column 5"; tint: $teal; }
                Item { text: "column 6"; tint: $violet; }
            }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `direction` | [§ 9.11](#911-direction) |

**Groupes** : mise en page, texte (hérité par les enfants), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : barres de défilement `border`, `muted` sous le pointeur ou pendant le glisser.

Ce qui dépasse est découpé, sous la bordure ; le `padding` défile avec l'enfant. Une barre apparaît
quand l'enfant dépasse (sortie interactive) et prend sa place dans la zone. La molette fait défiler
la zone la plus profonde sous le pointeur qui déborde ; Maj la rend horizontale.

La taille `auto` d'un `Scroll` est celle de son contenu : pour qu'il défile, son parent la lui donne
(`flex: 1 1 0;`, `height: 200px;`…).

### 8.15 `Separator`

Trait horizontal ou vertical.

![Separator](images/widget-separator.svg)

<details>
<summary><code>images/widget-separator.layout</code></summary>

```
// 640x120: Separator
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "orientation: horizontal;"; }
        Column {
            use frame;
            gap: 8px;
            justify: center;
            Label { text: "above"; }
            Separator { color: muted; }
            Label { text: "below"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "orientation: vertical;"; }
        Row {
            use frame;
            gap: 12px;
            align: center;
            justify: center;
            Label { text: "left"; }
            Separator { orientation: vertical; length: 40px; color: muted; }
            Label { text: "right"; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `orientation` | [§ 9.34](#934-orientation) |
| `thickness` | [§ 9.47](#947-thickness) |
| `length` | [§ 9.25](#925-length) |
| `color` | [§ 9.8](#98-color) |

**Groupes** : mise en page. `color` est celle du trait : elle n'est pas héritée.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : trait `border`.

Dans un `ContextMenu` ou un `Menu` (§ 7.9), il est horizontal, en travers du menu dans son
`padding`, dans une ligne de la hauteur de son `thickness` plus 8 px, avec le trait au milieu. Son
`orientation`, sa `length` et son groupe mise en page y sont sans effet ; il n'a ni événement ni
état.

### 8.16 `Slider`

Nombre choisi en glissant. Un triangle à chaque bout le distingue d'un `TextEdit` ; la valeur est
entre les deux. Sa taille `auto` est de 110 px × 16 px, plus le `padding`.

![Slider](images/widget-slider.svg)

<details>
<summary><code>images/widget-slider.layout</code></summary>

```
// 640x100: Slider
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text-align: left;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 100; value: 70; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: center;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 100; value: 70; text-align: center; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `min`, `max` | [§ 9.29](#929-min-max) |
| `step` | [§ 9.42](#942-step) |
| `value` | [§ 9.51](#951-value) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groupes** : mise en page, texte.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | appui, puis à chaque mouvement | valeur, nombre | flottant |
| `release` | fin du glisser | dernière valeur, nombre | flottant |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`. Les deux états durent jusqu'à la fin du glisser.

**Couleurs** : bordure `border`, triangles `muted`, valeur `color`.

`value` est affichée telle quelle : l'arrondir revient à l'hôte.

### 8.17 `Spacer`

Espace vide, le plus souvent avec `grow: 1;` pour écarter ses voisins.

![Spacer](images/widget-spacer.svg)

<details>
<summary><code>images/widget-spacer.layout</code></summary>

```
// 640x190: Spacer
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Spacer {{ grow: 1; }} between A and B"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Spacer { grow: 1; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Spacer {{ width: 60px; }} between A and B"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Spacer { width: 60px; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

**Groupes** : mise en page.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

### 8.18 `Splitter`

Trait à glisser entre deux enfants d'une `Row` ou d'une `Column` (ailleurs : avertissement au
dessin). Il prend toute la longueur de l'axe secondaire.

![Splitter](images/widget-splitter.svg)

<details>
<summary><code>images/widget-splitter.layout</code></summary>

```
// 640x140: Splitter
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Row: dragging it changes the width of A"; }
        Row {
            use frame;
            Item { text: "A"; width: 120px; }
            Splitter { color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Column: dragging it changes the height of A"; }
        Column {
            use frame;
            Item { text: "A"; height: 30px; }
            Splitter { color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `thickness` | [§ 9.47](#947-thickness) |
| `color` | [§ 9.8](#98-color) |

**Groupes** : mise en page. `color` est celle du trait : elle n'est pas héritée, et `muted` la
remplace sous le pointeur, sauf si un bloc d'état l'écrit (§ 5.11).

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | à chaque mouvement | taille du node redimensionné, en px | flottant |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`. Les deux états durent jusqu'à la fin du glisser.

**Couleurs** : trait `border`, `muted` sous le pointeur ou pendant le glisser.

Le glisser change la taille du node précédent, ou du suivant si seul le précédent grandit (`grow`),
entre ses bornes `min-*` et `max-*` ; les nodes qui grandissent donnent ou prennent la place. La
taille choisie l'emporte sur `flex`, `width` ou `height`, jusqu'à ce que leur valeur change ; le
node ne grandit plus, et cède si la place manque.

### 8.19 `Stack`

Superpose ses enfants, le dernier au-dessus, chacun placé par ses `anchor`, `x` et `y`. Sa taille
`auto` est celle de son plus grand enfant visible.

![Stack](images/widget-stack.svg)

<details>
<summary><code>images/widget-stack.layout</code></summary>

```
// 640x190: Stack
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "children placed by anchor, x and y, the last one on top"; }
        Stack {
            use frame;
            Item { text: "anchor: center;"; anchor: center; width: 220px; height: 90px; }
            Item { text: "anchor: top-right;"; tint: $teal; anchor: top-right; }
            Item {
                text: "anchor: center; x: 90px; y: 40px;";
                tint: $violet;
                anchor: center;
                x: 90px;
                y: 40px;
            }
        }
    }
}
```

</details>

**Groupes** : mise en page, texte (hérité par les enfants), décor. Les enfants ont `anchor`, `x` et
`y` en plus du reste.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

Un enfant ne cache pas forcément au pointeur ceux qui sont derrière lui : voir § 12.3.

### 8.20 `Tab`

Onglet d'un `Tabs` : son titre dans la barre, et sa page, son unique enfant, montrée quand l'onglet
est celui choisi (§ 8.21). Un `Tab` ne s'écrit que dans un `Tabs`.

![Tab](images/widget-tab.svg)

<details>
<summary><code>images/widget-tab.layout</code></summary>

```
// 640x150: Tab
import "shared/doc.layout";

// Tabs drawn as pills: the :checked block replaces the mark.
style pill {
    rounding: 4px;
    :checked { background: primary; color: $white; border: 0; }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "default mark of the chosen tab"; }
        Tabs {
            use frame;
            Tab { title: "Mixer"; Label { text: "Mixer page"; margin: 8px 0; } }
            Tab { title: "Editor"; Label { text: "Editor page"; margin: 8px 0; } }
            Tab { title: "Disabled"; enabled: false; Label { text: "Never chosen"; } }
        }
    }
    Column {
        use cell;
        Label { use caption; text: ":checked {{ background: primary; color: $white; border: 0; }}"; }
        Tabs {
            use frame;
            gap: 4px;
            Tab { title: "Mixer"; use pill; Label { text: "Mixer page"; margin: 8px 0; } }
            Tab { title: "Editor"; use pill; Label { text: "Editor page"; margin: 8px 0; } }
            Tab { title: "Disabled"; use pill; enabled: false; Label { text: "Never chosen"; } }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `title` | [§ 9.48](#948-title) |
| `min-width`, `max-width` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groupes** : texte (hérité par la page).

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`, `:disabled`, `:checked`.

**Couleurs** : titre `color`, marque de l'onglet choisi `primary`.

Le rectangle d'un `Tab` est sa place dans la barre : son titre dans son `padding`, centré sauf si le
`Tab` écrit `text-align`, tronqué si la place est plus étroite que le titre (`max-width`). La page
est placée par le `Tabs`, sous la barre : elle n'est pas sur son `Tab`, qui n'est survolé que quand
le pointeur est sur sa place, et un clic dans la page ne remonte pas jusqu'à lui (§ 12.3). Un
`ContextMenu` écrit dans un `Tab` s'ouvre par un clic sur sa place.

L'onglet choisi a une marque : un trait de la couleur `primary`, épais de 2 px, en bas de sa place,
par-dessus le trait de la barre. Un bloc `:checked` qui écrit `border` ou l'un de ses côtés la
remplace.

Un `Tab` désactivé (§ 9.12) n'est pas choisi par un clic ; sa page, si elle est montrée, est
désactivée aussi. Un `Tab` qui n'est pas `visible` n'a pas de place dans la barre, et sa page n'est
jamais montrée. Un second enfant visible d'un `Tab` est ignoré, avec un avertissement.

### 8.21 `Tabs`

Onglets : une barre avec le titre de chaque `Tab`, de gauche à droite, puis la page de l'onglet
choisi sous la barre. Un clic sur un onglet le choisit.

![Tabs](images/widget-tabs.svg)

<details>
<summary><code>images/widget-tabs.layout</code></summary>

```
// 640x170: Tabs
import "shared/doc.layout";

// Three tabs and their pages.
component Settings($chosen) {
    Tabs {
        use frame;
        value: $chosen;
        Tab {
            title: "General";
            Column {
                padding: 8px 0;
                gap: 6px;
                Toggle { text: "Loop"; value: true; }
                Toggle { text: "Metronome"; value: false; }
            }
        }
        Tab {
            title: "Audio";
            Column {
                padding: 8px 0;
                gap: 6px;
                Label { text: "Volume"; }
                Slider { value: 70; }
            }
        }
        Tab {
            title: "MIDI";
            Column {
                padding: 8px 0;
                Label { text: "No device"; color: muted; }
            }
        }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Settings { chosen: 0; }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 1;"; }
        Settings { chosen: 1; }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `value` | [§ 9.51](#951-value) |
| `gap` | [§ 9.18](#918-gap) |

**Groupes** : mise en page, texte (hérité par les onglets), décor.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | clic sur un autre onglet que celui choisi | index de l'onglet, entier | type entier, ou flottant |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : trait de la barre `border`.

Les enfants d'un `Tabs` sont des nodes `Tab`, écrits ou générés par `for` et `if`, et
éventuellement un `ContextMenu`, un `Overlay` ou un `Dialog`. Tout autre enfant est une erreur au
chargement, comme un `Tab` hors d'un `Tabs`. Un onglet est désigné par son index parmi les nodes
`Tab`, à partir de 0, dans l'ordre d'écriture.

**Onglet choisi.** Sans `value` (ou avec `null`), le moteur le garde : le premier onglet au départ,
puis celui choisi par un clic, que `change` signale à l'hôte. Avec `value`, l'hôte le garde, comme
pour un `Combo` (§ 9.51) : un clic émet seulement `change`, et la page change quand l'hôte a
modifié ses données. `value` est ramenée dans les bornes des onglets. Si l'onglet choisi n'est pas
visible, le premier visible est montré. Une sortie statique montre l'onglet de `value`, sinon le
premier.

L'onglet gardé par le moteur suit le chemin du `Tabs`, comme une position de défilement (§ 5.6) ;
il est gardé quand le layout est rechargé, pas d'une exécution à l'autre. Un
hôte qui doit le garder, ou choisir lui-même l'onglet, écrit `value`.

**Barre et page.** Les places des onglets se suivent depuis la gauche, séparées par `gap`, toutes
de la hauteur de la plus haute. Un trait de la couleur `border`, épais de 1 dpx, traverse le bas de
la barre, sous les onglets. La page de l'onglet choisi remplit le reste du contenu du `Tabs`, sa
`margin` déduite. La taille `auto` du `Tabs` est celle de la barre et de sa plus grande page :
toutes les pages des onglets visibles sont mesurées, pour que la taille ne change pas d'un onglet à
l'autre, mais seule la page montrée est dessinée et reçoit le pointeur.

### 8.22 `TextEdit`

Saisie de texte, sur une ou plusieurs lignes. Sa taille `auto` est de 150 px × 16 px, sur une ligne
comme sur plusieurs, plus le `padding` (`3px 5px`, soit 160 px × 22 px).

![TextEdit](images/widget-textedit.svg)

<details>
<summary><code>images/widget-textedit.layout</code></summary>

```
// 640x120: TextEdit
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "multiline: false;"; }
        Row {
            use frame centered;
            TextEdit { value: "Autumn Leaves"; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "multiline: true;"; }
        Row {
            use frame centered;
            TextEdit {
                multiline: true;
                value: "First line\nSecond line";
                width: 180px;
                height: 44px;
            }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `value` | [§ 9.51](#951-value) |
| `multiline` | [§ 9.31](#931-multiline) |
| `placeholder` | [§ 9.37](#937-placeholder) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groupes** : mise en page, texte.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | à chaque modification | texte entier, chaîne | `std::string` |
| `submit` | touche Entrée, sauf `multiline` | texte entier, chaîne | `std::string` |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`, `:focus` tant qu'il a le focus.

**Couleurs** : bordure `border`, tous ses côtés `primary` avec le focus, sauf si un bloc `:focus`
écrit sa `border` ou une `border-*` ; sélection `primary` à 35 % ; texte et curseur `color` ;
`placeholder` `muted` ; barres de défilement comme celles d'un `Scroll`.

Sur une seule ligne, le texte est centré verticalement et un saut de ligne devient une espace. En
`multiline`, il part du haut, sans retour à la ligne automatique ; des barres de défilement
apparaissent quand il dépasse (sortie interactive), et le `padding` défile avec lui. Une tabulation
devient quatre espaces. Échap retire le focus.

**Après `submit`.** Tant qu'il a le focus, un `TextEdit` affiche le texte en cours de saisie, pas
`value`. La seule exception est la frame qui suit un `submit` traité par `on submit` : si l'action a
laissé une `value` différente du texte, `value` le remplace, curseur à la fin, et le focus reste.
L'hôte peut ainsi vider le champ, ou corriger ce qui a été tapé :

```
TextEdit { value: $message; on change: set_message($value); on submit: send(); }
```

Sans `on change`, l'hôte ne connaît pas le texte avant `submit` : si l'action ne l'écrit pas dans
les données, le champ revient à l'ancienne `value`.

### 8.23 `Toggle`

Case à cocher, avec un texte facultatif. Une case de 13 px, à gauche et centrée en hauteur, est
pleine (couleur `box-color`) quand la valeur est vraie. Le texte est placé 5 px plus loin ;
cliquer dessus vaut cliquer sur la case.

![Toggle](images/widget-toggle.svg)

<details>
<summary><code>images/widget-toggle.layout</code></summary>

```
// 640x100: Toggle
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: false;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: false; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: true;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "without text"; }
        Row {
            use frame centered;
            Toggle { value: true; }
        }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `value` | [§ 9.51](#951-value) |
| `box-color` | [§ 9.5](#95-box-color) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groupes** : mise en page, texte.

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | clic | nouvel état, booléen | `bool` |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`, `:checked` tant que sa `value` est `true`. Un état
change la case par sa `box-color` une fois cochée, par sa `color` sinon.

**Couleurs** : case `color` à 40 %, `box-color` une fois cochée, `primary` par défaut ; texte
`color`.

### 8.24 `Tooltip`

Infobulle : boîte de texte montrée près du pointeur quand il reste sur un node qui a un `tooltip`
(§ 9.50). `Tooltip` ne s'écrit que comme type style, qui donne l'apparence de toutes les
infobulles ; écrit comme node, c'est une erreur au chargement.

```
style Tooltip {
    background: control;
    padding: 4px 8px;
    rounding: 4px;
    font: ui 11px;
}

Button {
    icon: play;
    tooltip: "Play (Space)";
    on click: transport_play();
}
Label { text: $name; tooltip: "Track {$index}\n{$path}"; }
```

**Node.** L'infobulle montrée est celle du node survolé le plus profond (§ 5.11) dont le `tooltip`
n'est pas vide. Il n'y en a donc aucune tant que la liste d'un `Combo` ou un menu contextuel est
ouvert, ni tant que le bouton gauche est enfoncé (appui, glissement d'un `Slider`, d'un `Splitter`
ou d'un `Dialog`) ; seul l'`Overlay` du dessus, ou le `Dialog` sous le pointeur, en montre une.

**Affichage.** L'infobulle apparaît quand le pointeur est resté 500 ms sur le node, sans bouger,
sans molette et sans touche. Elle disparaît quand le pointeur quitte le node, et sur un appui, la
molette ou une touche ; après un appui, elle ne revient qu'une fois que le pointeur a quitté le
node. Tant qu'une infobulle est montrée, ou moins de 300 ms après sa disparition, l'infobulle d'un
autre node apparaît sans délai. Un texte qui change pendant qu'elle est montrée est mis à jour sur
place ; un texte vide la cache. Les délais sont ceux du moteur, pas du fichier.

**Place.** Son coin haut gauche est 16 px sous le pointeur, à la même abscisse. Elle reste toujours
entièrement dans la racine : elle se décale vers la gauche si elle dépasse à droite, et passe
au-dessus du pointeur si elle ne tient pas en dessous et qu'il y a plus de place au-dessus. Une fois
montrée, elle ne bouge plus : elle ne suit pas le pointeur.

**Contenu.** Le texte de `tooltip`, une ligne par `\n`, dans le `padding`. Pas de retour à la ligne
automatique : une ligne plus large que `max-width`, ou que la racine, est tronquée avec « … ». Les
`px` et la police suivent le `zoom` du node. Avec `markup` sur le node, ses balises changent
l'apparence de ses mots (§ 9.28).

**Dessin.** Devant tout : racine, `Dialog`, `Overlay`, liste d'un `Combo` et menu contextuel (elle
n'apparaît pas quand l'un des deux derniers est ouvert). Elle ne prend pas le pointeur : le survol
et les clics restent ceux des nodes sous elle.

Une sortie statique ne dessine pas d'infobulle (§ 14.3).

| Propriété | § |
|---|---|
| `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) |

**Groupes** : texte, décor.

Pas d'événement.

**Blocs d'état** : aucun.

**Couleurs** : fond `background`, bordure `border`, texte `color`.

### 8.25 `Tree`

Arbre : ses nodes `TreeItem`, une ligne sous l'autre, les sous-éléments d'un élément ouvert sous
lui, décalés.

![Tree](images/widget-tree.svg)

<details>
<summary><code>images/widget-tree.layout</code></summary>

```
// 640x170: Tree
import "shared/doc.layout";

// Two groups of tracks and a track; the first group opened by `open`.
component Session($open) {
    Tree {
        use frame;
        TreeItem {
            text: "Drums";
            icon: "folder";
            open: $open;
            TreeItem { text: "Kick"; icon: "music"; }
            TreeItem { text: "Snare"; icon: "music"; selected: true; }
            TreeItem { text: "Hats"; icon: "music"; }
        }
        TreeItem {
            text: "Keys";
            icon: "folder";
            TreeItem { text: "Piano"; icon: "music"; }
        }
        TreeItem { text: "Click"; icon: "music"; }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "closed at first"; }
        Session { open: false; }
    }
    Column {
        use cell;
        Label { use caption; text: "open: true; on Drums, Snare selected"; }
        Session { open: true; }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |

**Groupes** : mise en page, texte (hérité par les éléments), décor.

**Événements** : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover` ; `:pressed` avec un `on click`.

**Couleurs** : aucune à lui, celles de ses éléments.

Les enfants d'un `Tree` sont des nodes `TreeItem`, écrits ou générés par `for`, `if` et des
composants, et éventuellement un `ContextMenu`, un `Overlay` ou un `Dialog`. Tout autre enfant est
une erreur au chargement, comme un `TreeItem` hors d'un `Tree` ou d'un autre `TreeItem`.

**Lignes.** Les éléments visibles se suivent depuis le haut dans l'ordre de lecture, chacun suivi de
ses sous-éléments quand il est ouvert, séparés par `gap`. Chaque ligne prend toute la largeur du
contenu du `Tree`, et sa hauteur mesurée. La taille `auto` du `Tree` est celle de ses lignes : la
plus large, et la somme de leurs hauteurs ; elle change quand un élément est ouvert ou fermé. Un
`Tree` ne défile pas : un long arbre se met dans un `Scroll` (§ 8.14).

**Profondeur.** Un arbre des données, de profondeur quelconque, est dessiné par un composant qui
s'instancie dans sa racine (§ 5.4) :

```
component Folder($folder) {
    TreeItem {
        text: $folder.name;
        for $child in $folder.children {
            Folder { folder: $child; }
        }
    }
}

Tree {
    for $folder in $folders {
        Folder { folder: $folder; }
    }
}
```

Tous les éléments sont construits à chaque frame, ouverts ou non : un très grand arbre coûte cher
(§ 16).

### 8.26 `TreeItem`

Élément d'un `Tree` : sa ligne, avec une flèche, une icône et un texte, puis ses sous-éléments, les
nodes `TreeItem` qu'il contient, montrés sous lui quand il est ouvert. Un `TreeItem` ne s'écrit que
dans un `Tree` ou dans un autre `TreeItem`.

![TreeItem](images/widget-treeitem.svg)

<details>
<summary><code>images/widget-treeitem.layout</code></summary>

```
// 640x130: TreeItem
import "shared/doc.layout";

// Selection drawn by a :checked block instead of the default background.
style chosen {
    :checked { background: primary; color: $white; }
}

// A track: its name, then its mute Toggle at the right edge of the row.
component Track($name, $selected, $muted, $look) {
    TreeItem {
        text: $name;
        icon: "music";
        selected: $selected;
        use $look;
        Spacer { grow: 1; }
        Toggle { text: "Mute"; value: $muted; }
    }
}

// A group with two tracks, the first one selected.
component Group($look) {
    Tree {
        use frame;
        TreeItem {
            text: "Drums";
            icon: "folder";
            open: true;
            Track { name: "Kick"; selected: true; muted: false; look: $look; }
            Track { name: "Snare"; selected: false; muted: true; look: $look; }
        }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "children of the row, default selection"; }
        Group { }
    }
    Column {
        use cell;
        Label { use caption; text: ":checked {{ background: primary; color: $white; }}"; }
        Group { look: chosen; }
    }
}
```

</details>

| Propriété | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `icon-size` | [§ 9.21](#921-icon-size) |
| `gap` | [§ 9.18](#918-gap) |
| `open` | [§ 9.33](#933-open-open-on) |
| `selected` | [§ 9.39](#939-selected) |
| `height` | [§ 9.53](#953-width-height) |
| `min-height`, `max-height` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `tooltip` | [§ 9.50](#950-tooltip) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groupes** : texte (hérité par sa ligne et ses sous-éléments).

| Événement | Quand | `$value` | Paramètre C++ |
|---|---|---|---|
| `change` | clic sur sa flèche, double clic sur sa ligne | nouvel état ouvert, booléen | `bool` |

En plus : `click`, `right-click`, `double-click`.

**Blocs d'état** : `:hover`, `:pressed`, `:disabled`, `:checked`.

**Couleurs** : texte et icône `color`, flèche `muted`, sélection `primary` à 30 % d'opacité.

**Ligne.** Le rectangle d'un `TreeItem` est sa ligne, placée par le `Tree` : toute sa largeur, et la
hauteur de son contenu dans son `padding`. Dans le contenu, depuis la gauche : un pas par niveau, la
largeur de la flèche et `gap` (aucun pour un élément du `Tree` lui-même), la place de la flèche,
large comme la taille de police, puis l'`icon` et le `text`, chacun après `gap`. Les enfants qui ne
sont pas des nodes `TreeItem` suivent en ligne, après `gap`, centrés verticalement : un
`Spacer { grow: 1; }` pousse les suivants contre le bord droit. Le texte est toujours après la
flèche et l'icône, tronqué par « … » quand la ligne est trop étroite.

Les sous-éléments sont des lignes du `Tree`, sous la ligne de leur élément, qui n'est pas sur eux :
le survol d'un sous-élément ne remonte pas jusqu'à son `TreeItem`, et un clic dans un sous-élément
remonte au `Tree` sans passer par lui (§ 12.3). Un `ContextMenu` écrit dans un `TreeItem` s'ouvre
par un clic sur sa ligne.

**Flèche.** Un élément qui a des sous-éléments visibles a une flèche, un triangle de la couleur
`muted`, pointé vers la droite quand l'élément est fermé, vers le bas quand il est ouvert ; les
autres éléments gardent sa place, vide, pour que les textes d'un niveau soient alignés. Un clic sur
la flèche ouvre ou ferme l'élément, comme un double clic ailleurs sur sa ligne ; le `click` de la
ligne est émis dans les deux cas.

**État ouvert.** Sans `open` (ou avec `null`), le moteur le garde : fermé au départ, puis ouvert ou
fermé par l'utilisateur, `change` le signalant à l'hôte. Avec `open`, l'hôte le garde, comme `value`
pour un `Tabs` (§ 8.21) : un clic émet seulement `change`, et les sous-éléments sont montrés quand
l'hôte a modifié ses données. L'état gardé par le moteur suit le chemin de l'élément, comme
l'onglet d'un `Tabs` (§ 5.6) ; il est gardé quand le layout est rechargé, pas
d'une exécution à l'autre. Une sortie statique montre les sous-éléments des éléments dont `open` est
`true`.

**Sélection.** Le moteur ne sélectionne rien : l'hôte écrit `selected` d'après ses données, et le
change sur `click`, par exemple. Un élément sélectionné est dans l'état `:checked` ; sans bloc
`:checked` qui écrit `background`, sa ligne a un fond de la couleur `primary` à 30 % d'opacité,
avec son `rounding`.

Un `TreeItem` désactivé (§ 9.12) n'est ni ouvert ni fermé par l'utilisateur ; ses sous-éléments,
s'ils sont montrés, sont désactivés aussi. Un `TreeItem` qui n'est pas `visible` n'a pas de ligne,
ni ses sous-éléments.

## 9. Propriétés

Les propriétés et leurs sections sont dans l'ordre alphabétique. Une section qui en réunit plusieurs
est à la place de la première de son titre.

| Propriété | § | Rôle |
|---|---|---|
| `align` | [§ 9.1](#91-align) | place des enfants sur l'axe secondaire |
| `anchor` | [§ 9.2](#92-anchor) | place dans un `Stack`, ou d'un `Dialog` dans la racine |
| `background` | [§ 9.3](#93-background-background-) | shorthand des `background-*` |
| `background-color` | [§ 9.3](#93-background-background-) | couleur de fond |
| `background-image` | [§ 9.3](#93-background-background-) | images de fond |
| `background-origin` | [§ 9.3](#93-background-background-) | zone où sont placées les images de fond |
| `background-position` | [§ 9.3](#93-background-background-) | place des images de fond |
| `background-position-x` | [§ 9.3](#93-background-background-) | place des images de fond, à l'horizontale |
| `background-position-y` | [§ 9.3](#93-background-background-) | place des images de fond, à la verticale |
| `background-repeat` | [§ 9.3](#93-background-background-) | répétition des images de fond |
| `background-size` | [§ 9.3](#93-background-background-) | taille des images de fond |
| `border`, `border-*` | [§ 9.4](#94-border-border-) | bordure, de tous les côtés ou d'un seul |
| `box-color` | [§ 9.5](#95-box-color) | couleur de la case d'un `Toggle` coché |
| `cell-height` | [§ 9.6](#96-cell-height) | hauteur des lignes d'une `Grid` |
| `checked` | [§ 9.7](#97-checked) | coche d'un `MenuItem` |
| `color` | [§ 9.8](#98-color) | couleur du texte, des icônes ou du trait |
| `columns` | [§ 9.9](#99-columns) | nombre de colonnes d'une `Grid` |
| `content-align` | [§ 9.10](#910-content-align) | place du contenu d'un `Button` |
| `direction` | [§ 9.11](#911-direction) | axes de défilement d'un `Scroll` |
| `enabled` | [§ 9.12](#912-enabled) | node utilisable ou non |
| `fit` | [§ 9.13](#913-fit) | place de l'image dans une `Image` |
| `flex` | [§ 9.14](#914-flex) | shorthand de `flex-grow`, `flex-shrink` et `flex-basis` |
| `flex-basis` | [§ 9.15](#915-flex-basis) | taille avant le partage de l'espace libre |
| `flex-grow` | [§ 9.19](#919-grow-flex-grow) | part de l'espace libre |
| `flex-shrink` | [§ 9.16](#916-flex-shrink) | part de la réduction quand la place manque |
| `font` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | shorthand de `font-name`, `font-weight`, `font-style` et `font-size` |
| `font-name` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | famille de police |
| `font-size` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | taille de police |
| `font-style` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | italique ou non |
| `font-weight` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | regular ou gras |
| `gap` | [§ 9.18](#918-gap) | espace entre les enfants |
| `grow` | [§ 9.19](#919-grow-flex-grow) | shorthand de `flex: N 0 auto;` |
| `height` | [§ 9.53](#953-width-height) | hauteur du node |
| `icon` | [§ 9.20](#920-icon) | icône affichée |
| `icon-size` | [§ 9.21](#921-icon-size) | taille de l'icône d'un `Button` ou d'un `TreeItem` |
| `image` | [§ 9.22](#922-image) | image affichée |
| `items` | [§ 9.23](#923-items) | choix d'un `Combo` |
| `justify` | [§ 9.24](#924-justify) | répartition des enfants sur l'axe principal |
| `length` | [§ 9.25](#925-length) | longueur d'un `Separator` |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) | espace entre les lettres |
| `margin`, `margin-*` | [§ 9.27](#927-margin-margin-) | espace autour du node |
| `markup` | [§ 9.28](#928-markup) | balises dans les textes du node |
| `max` | [§ 9.29](#929-min-max) | borne haute d'un `Slider` |
| `max-height` | [§ 9.30](#930-min--max-) | hauteur maximale |
| `max-width` | [§ 9.30](#930-min--max-) | largeur maximale |
| `min` | [§ 9.29](#929-min-max) | borne basse d'un `Slider` |
| `min-height` | [§ 9.30](#930-min--max-) | hauteur minimale |
| `min-width` | [§ 9.30](#930-min--max-) | largeur minimale |
| `multiline` | [§ 9.31](#931-multiline) | `TextEdit` sur plusieurs lignes |
| `opacity` | [§ 9.32](#932-opacity) | opacité du texte, de l'icône ou de l'image |
| `open` | [§ 9.33](#933-open-open-on) | sous-éléments d'un `TreeItem` montrés, `ContextMenu` ouvert |
| `open-on` | [§ 9.33](#933-open-open-on) | clic qui ouvre un `ContextMenu` |
| `orientation` | [§ 9.34](#934-orientation) | direction d'un `Separator` |
| `overflow` | [§ 9.35](#935-overflow) | sort d'un texte trop large |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) | espace entre le bord et le contenu |
| `placeholder` | [§ 9.37](#937-placeholder) | texte affiché par un `TextEdit` vide |
| `rounding` | [§ 9.38](#938-rounding) | rayon des coins |
| `selected` | [§ 9.39](#939-selected) | `TreeItem` sélectionné par l'hôte |
| `shortcut` | [§ 9.40](#940-shortcut) | touches montrées par un `MenuItem` |
| `size` | [§ 9.41](#941-size) | taille d'une `Icon` |
| `step` | [§ 9.42](#942-step) | écart entre deux valeurs d'un `Slider` |
| `stroke` | [§ 9.43](#943-stroke) | épaisseur des traits d'une `Icon` |
| `text` | [§ 9.44](#944-text) | texte affiché |
| `text-align` | [§ 9.45](#945-text-align) | alignement du texte |
| `text-decoration` | [§ 9.46](#946-text-decoration) | traits sous, sur ou à travers le texte |
| `thickness` | [§ 9.47](#947-thickness) | épaisseur d'un `Separator` ou d'un `Splitter` |
| `title` | [§ 9.48](#948-title) | texte de la barre de titre d'un `Dialog` |
| `title-background` | [§ 9.49](#949-title-background) | fond de la barre de titre d'un `Dialog` |
| `tooltip` | [§ 9.50](#950-tooltip) | texte de l'infobulle du node |
| `value` | [§ 9.51](#951-value) | valeur affichée par un contrôle |
| `visible` | [§ 9.52](#952-visible) | node affiché ou non |
| `width` | [§ 9.53](#953-width-height) | largeur du node |
| `x` | [§ 9.54](#954-x-y) | décalage horizontal par rapport à `anchor` |
| `y` | [§ 9.54](#954-x-y) | décalage vertical par rapport à `anchor` |
| `zoom` | [§ 9.55](#955-zoom) | facteur sur les `px` et les polices |

Une propriété écrite sur un type qui ne l'accepte pas est une erreur au chargement. Une valeur de
mauvais type ou de mauvaise unité aussi, ou un avertissement au dessin si elle n'y est connue
qu'alors ; la propriété est alors ignorée (§ 7.1). **Widgets** donne les types sur lesquels la
propriété agit ; une propriété héritée est acceptée par tous. `Tooltip` n'y est pas compté : il
n'accepte que les propriétés du § 8.24.

`null` est accepté par toutes les propriétés. Une valeur lue dans les données peut donner un
mot-clé, une couleur ou un nom sous forme de chaîne (`"center"`). Une propriété dont les valeurs
sont des booléens accepte aussi un nombre, vrai s'il n'est pas 0 ; une chaîne n'est pas un booléen,
sauf pour `visible` et `enabled`, qui lisent toute valeur comme un `if` (§ 5.5).

Un nom d'icône est enregistré, une famille de polices et un nom d'image sont chargés par l'hôte
avant le chargement (§ 13.2) ; les seuls noms de couleur sont les six couleurs du moteur
(`border`, `primary`…, § 11.2).

### 9.1 `align`

- **Valeurs** : `start`, `center`, `end`, `stretch`
- **Widgets** : `Row`, `Column`

Place des enfants sur l'axe secondaire : la verticale dans une `Row`, l'horizontale dans une
`Column`. `stretch` donne toute la place aux enfants dont la taille est `auto` sur cet axe.

![align](images/align.svg)

<details>
<summary><code>images/align.layout</code></summary>

```
// 640x140: align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "align: stretch;"; }
        Row {
            use frame;
            gap: 6px;
            align: stretch;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: start;"; }
        Row {
            use frame;
            gap: 6px;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: center;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: end;"; }
        Row {
            use frame;
            gap: 6px;
            align: end;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.2 `anchor`

- **Valeurs** : `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`,
  `bottom-right`
- **Widgets** : enfant d'un `Stack`, `Dialog`

Place du node dans l'espace à l'intérieur du `padding` de son `Stack`, ou d'un `Dialog` dans la
racine. Acceptée sur les autres nodes, où elle est sans effet.

![anchor](images/anchor.svg)

<details>
<summary><code>images/anchor.layout</code></summary>

```
// 640x190: anchor
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "anchor, in a Stack"; }
        Stack {
            use frame;
            Item { text: "top-left"; anchor: top-left; }
            Item { text: "top"; anchor: top; }
            Item { text: "top-right"; anchor: top-right; }
            Item { text: "left"; anchor: left; }
            Item { text: "center"; tint: $violet; anchor: center; }
            Item { text: "right"; anchor: right; }
            Item { text: "bottom-left"; anchor: bottom-left; }
            Item { text: "bottom"; anchor: bottom; }
            Item { text: "bottom-right"; anchor: bottom-right; }
        }
    }
}
```

</details>

### 9.3 `background`, `background-*`

- **Propriétés** : `background`, `background-color`, `background-image`, `background-position`,
  `background-position-x`, `background-position-y`, `background-size`, `background-repeat`,
  `background-origin`
- **Valeurs** : couleur, ou images et couleur, voir plus bas
- **Widgets** : `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Overlay`, `Dialog`, `Button`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`, `MenuItem`

Remplissage du rectangle du node, arrondi par `rounding`. Celui d'un `Overlay` couvre toute la
racine.

![background](images/background.svg)

<details>
<summary><code>images/background.layout</code></summary>

```
// 640x110: background
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "background: $teal;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $teal;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "background: #2f5fb3;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: #2f5fb3;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "background: rgb(60, 198, 180, 0.4);"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: rgb(60, 198, 180, 0.4);
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

#### Propriétés

Comme en CSS, le fond d'un node est une couleur sous un nombre quelconque d'images, et `background`
est le **shorthand** des propriétés qui les décrivent, avec les noms, les valeurs et les valeurs
initiales de CSS :

| Propriété | Valeurs | Valeur initiale |
|---|---|---|
| `background-color` | couleur (§ 11.1) | transparent |
| `background-image` | image, comme `image` (§ 9.22) ; `null` : aucune | `null` |
| `background-position` | shorthand de `background-position-x` et `background-position-y` | `0% 0%` |
| `background-position-x` | `left`, `center`, `right`, longueur ou `%` ; `left` ou `right`, puis une longueur ou `%` | `0%` |
| `background-position-y` | `top`, `center`, `bottom`, longueur ou `%` ; `top` ou `bottom`, puis une longueur ou `%` | `0%` |
| `background-size` | `cover`, `contain` ; `width`, ou `width height` : longueur, `%` ou `auto` | `auto` |
| `background-repeat` | `repeat`, `repeat-x`, `repeat-y`, `no-repeat` | `repeat` |
| `background-origin` | `padding-box`, `content-box` | `padding-box` |

```
Column {
    background: #202020;                                    // color alone
}

Column {
    background:
        image("images/logo.png") right 8px bottom 8px / 48px no-repeat,
        image("images/wood.png"),                           // repeated from the top left corner
        #202020;
}

Button {
    background-image: image("images/key.png");              // color of the type kept
    background-size: cover;
    background-position: center;
    :hover { background-color: $blue; }                     // image kept
    :pressed { background-position: center 1px; }
    on click: play();
}
```

Les longueurs sont en `px` ou `dpx`. Les images sont dessinées sur la couleur, sous la bordure et le
contenu ; la couleur se voit là où elles ne la couvrent pas.

#### Place et taille

- **Zone** : les images sont placées dans le rectangle donné par `background-origin` : tout le node
  pour `padding-box`, l'intérieur de son `padding` pour `content-box`. Il n'y a pas de
  `border-box` : la bordure ne prend pas de place (§ 7.2), ce serait la même chose que
  `padding-box`. Pour un `Overlay`, le node est toute la racine.
- **Taille** : `auto` est la taille naturelle de l'image (§ 8.8). Une dimension `auto` ou non écrite
  suit les proportions ; `%` se rapporte à la zone. `cover` et `contain` gardent les proportions,
  comme au § 9.13 ; `100% 100%` étire l'image à la zone.
- **Position** : une longueur est la distance depuis la gauche ou depuis le haut. Après un côté,
  c'est la distance depuis ce côté, vers l'intérieur : `right 8px bottom 8px`. `%` met ensemble le
  même point de l'image et de la zone : `100%` vaut `right`, `50%` vaut `center`. Les valeurs
  négatives sont permises.
- **Écriture de `background-position`** : une valeur, l'autre axe étant `center` ; deux valeurs,
  `x y`, où deux mots-clés peuvent être dans n'importe quel ordre (`top right`) ; trois ou quatre
  valeurs, chaque côté suivi de sa distance (`right 8px center`). Avec deux valeurs, `left 8px` est
  donc `x` puis `y`.
- **Répétition** : depuis sa place, sur les deux axes ou sur un seul, jusqu'aux bords du node,
  `padding` compris.
- Couleur et images sont coupées au rectangle du node et à ses coins (`rounding`). Elles ne changent
  jamais sa taille.

![background-image](images/background-image.svg)

<details>
<summary><code>images/background-image.layout</code></summary>

```
// 640x330: background-image, position, size and repeat
import "shared/doc.layout";

$landscape = image("shared/landscape.png");
$logo = image("shared/logo.png");
$dots = image("shared/dots.png");

Column #main {
    padding: 16px;
    gap: 12px;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "background: $dots, $blue;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $dots, $blue;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background: $landscape center / cover;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $landscape center / cover;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background: $logo center / contain no-repeat $panel;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo center / contain no-repeat $panel;
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "position: right 8px bottom 8px;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo right 8px bottom 8px / 32px no-repeat $panel;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "repeat: repeat-x;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo left / 24px repeat-x $panel;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "origin: content-box;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                padding: 12px;
                background: $logo right top / 24px no-repeat content-box $panel;
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "three layers"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo right 8px bottom 8px / 32px no-repeat, $dots, $landscape center / cover;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background-image, background-size, …"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background-color: $panel;
                background-image: $logo, $logo, $logo;
                background-position: left 8px center, center, right 8px center;
                background-size: 24px, 40px;
                background-repeat: no-repeat;
            }
        }
    }
}
```

</details>

#### Plusieurs images

`background-image: image("a.png"), image("b.png");` dessine plusieurs images, séparées par des
virgules : la première devant, la dernière au fond. Leur nombre est celui de `background-image`. Les
autres propriétés, sauf `background-color`, sont aussi des listes : la première valeur va avec la
première image, et ainsi de suite. Une liste trop courte recommence à sa première valeur : une seule
valeur vaut pour toutes les images. Les valeurs en trop sont ignorées. Une image `null` garde sa
place dans la liste et n'est pas dessinée.

#### Shorthand

`background: layer, layer, …;`, chaque couche (layer) étant
`[image] [position [/ size]] [repeat] [origin] [color]` :

- Les parties d'une couche sont dans n'importe quel ordre, toutes facultatives, l'une au moins étant
  écrite ; une taille s'écrit après une position, séparée par `/`. La couleur n'est permise que dans
  la dernière couche.
- Comme en CSS, une partie non écrite revient à sa valeur initiale, celle du tableau ci-dessus et
  non le fallback du type : `background: $blue;` retire les images, et `background: image("a.png");`
  rend la couleur transparente. Pour n'en changer qu'une, par exemple dans un bloc d'état, écrire sa
  propre propriété.
- Dans `background`, un nom seul (`primary`) ou une chaîne est toujours une couleur. Une image
  chargée par l'hôte se donne par son nom dans `background-image`.
- Une variable peut porter des parties d'une couche, mais ni `,` ni `/`.

Dans ce document, « un bloc écrit son `background` » vaut aussi pour n'importe laquelle de ces
propriétés.

### 9.4 `border`, `border-*`

- **Propriétés** : `border`, `border-top`, `border-right`, `border-bottom`, `border-left`
- **Valeurs** : `thickness color`, ou `thickness` seule ; `0` : aucune
- **Widgets** : `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Button`, `Dialog`, `Combo`, `Slider`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`

Trait dessiné à l'intérieur du node, le long de son bord, sans prendre de place (§ 7.2). Une bordure
uniforme suit les coins arrondis ; une bordure par côté est un trait droit. `1px` grandit avec
l'échelle et le `zoom`, `1dpx` reste d'un pixel de sortie. La couleur absente vaut la couleur de
texte héritée. `border` est un shorthand des quatre côtés (§ 5.3) ; un côté écrit ne remplace que le
sien.

![border](images/border.svg)

<details>
<summary><code>images/border.layout</code></summary>

```
// 640x110: border
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "border: 1px muted;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border: 1px muted;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border: 3px $amber;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border: 3px $amber;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border-bottom: 2px $teal;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border-bottom: 2px $teal;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border-left: 4px red;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border-left: 4px $red;
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

### 9.5 `box-color`

- **Valeurs** : couleur
- **Widgets** : `Toggle`

Couleur qui remplit la case quand `value` est `true`. Le cadre de la case non cochée n'est pas
concerné : il suit `color` (§ 8.23).

![box-color](images/box-color.svg)

<details>
<summary><code>images/box-color.layout</code></summary>

```
// 640x100: box-color
import "shared/doc.layout";

style warning {
    box-color: $amber;
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "box-color: primary;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "box-color: $amber;"; }
        Row {
            use frame centered;
            Toggle { use warning; text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "box-color: $amber; value: false;"; }
        Row {
            use frame centered;
            Toggle { use warning; text: "Loop"; value: false; }
        }
    }
}
```

</details>

### 9.6 `cell-height`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Grid`

Hauteur de toutes les lignes. Elle doit être écrite : il n'y a pas de hauteur automatique.

![cell-height](images/cell-height.svg)

<details>
<summary><code>images/cell-height.layout</code></summary>

```
// 640x150: cell-height
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "cell-height: 24px;"; }
        Grid {
            use frame;
            gap: 6px;
            columns: 2;
            cell-height: 24px;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "cell-height: 36px;"; }
        Grid {
            use frame;
            gap: 6px;
            columns: 2;
            cell-height: 36px;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
}
```

</details>

### 9.7 `checked`

- **Valeurs** : booléen, ou `null`
- **Widgets** : `MenuItem`

Coche d'un `MenuItem`, écrite par l'hôte : `true` dessine une coche dans la colonne des icônes, à la
place de l'icône, et met l'élément dans l'état `:checked` ; `false` n'y dessine rien. Avec `null`,
le défaut, l'élément n'a pas de coche. Dès qu'un élément d'un menu écrit `true` ou `false`, le menu
garde la colonne des icônes, pour que les textes restent alignés. Le clic émet `click` et ferme les
menus comme pour tout élément : le moteur ne change jamais la valeur, l'hôte l'écrit d'après ses
données. Un choix parmi plusieurs s'écrit de la même façon, `true` sur un seul élément.

```
MenuItem { text: "Snap to grid"; checked: $snap; on click: toggle_snap(); }
```

### 9.8 `color`

- **Valeurs** : couleur (§ 11.1)
- **Widgets** : tous

Couleur des textes et des icônes du node et de ses descendants, et d'une bordure écrite sans
couleur. Celle d'un `Separator` ou d'un `Splitter` est la couleur de son trait : elle n'est pas
héritée. Les contrôles (`Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`) n'en héritent pas non
plus : sans valeur écrite, ils prennent celle de la racine virtuelle (§ 10), comme en CSS ; leurs
descendants
héritent la leur.

![color](images/color.svg)

<details>
<summary><code>images/color.layout</code></summary>

```
// 640x100: color
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "color: $amber; on the Row, color: $teal; on the last Label"; }
        Row {
            use frame;
            color: $amber;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; }
            Label { text: "inherited"; }
            Label { text: "color: teal;"; color: $teal; }
        }
    }
}
```

</details>

### 9.9 `columns`

- **Valeurs** : nombre
- **Widgets** : `Grid`

Nombre de colonnes, de même largeur. Au moins une.

![columns](images/columns.svg)

<details>
<summary><code>images/columns.layout</code></summary>

```
// 640x130: columns
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "columns: 1;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 1;
            Item { text: "1"; }
            Item { text: "2"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "columns: 2;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 2;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "columns: 3;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 3;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
            Item { text: "5"; }
            Item { text: "6"; }
        }
    }
}
```

</details>

### 9.10 `content-align`

- **Valeurs** : `center`, `left`
- **Widgets** : `Button`

Place du contenu du `Button` : icône et texte, ou enfants. `text-align` écrit sur un `Button` sans
enfants l'emporte.

![content-align](images/content-align.svg)

<details>
<summary><code>images/content-align.layout</code></summary>

```
// 640x100: content-align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "content-align: center;"; }
        Column {
            use frame;
            justify: center;
            Button { icon: play; text: "Play"; content-align: center; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "content-align: left;"; }
        Column {
            use frame;
            justify: center;
            Button { icon: play; text: "Play"; content-align: left; }
        }
    }
}
```

</details>

### 9.11 `direction`

- **Valeurs** : `vertical`, `horizontal`, `both`
- **Widgets** : `Scroll`

Axes de défilement. Sur les autres, l'enfant a exactement la place du `Scroll`.

![direction](images/direction.svg)

<details>
<summary><code>images/direction.layout</code></summary>

```
// 640x170: direction
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "direction: vertical;"; }
        Scroll {
            use frame;
            direction: vertical;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: horizontal;"; }
        Scroll {
            use frame;
            direction: horizontal;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: both;"; }
        Scroll {
            use frame;
            direction: both;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
}
```

</details>

### 9.12 `enabled`

- **Valeurs** : expression (§ 5.5)
- **Widgets** : tous, sauf `ContextMenu`

Un node désactivé, et tous les nodes qu'il contient, reste dessiné et garde sa place, mais les clics
sont sans effet : ni ses handlers, ni ses contrôles, ni son menu contextuel. Il prend toujours le
pointeur : le clic ne remonte pas aux nodes qui le contiennent, ni ne passe à ceux qui sont derrière
lui dans un `Stack`. Il garde son infobulle ; un `Scroll` défile toujours ; le texte d'un `TextEdit`
se sélectionne et se copie encore, sans se modifier. Un `MenuItem` ou un `Menu` désactivé est
affiché, ni mis en évidence ni choisi, et n'ouvre pas de sous-menu (§ 7.9).

`enabled: true;` dans un node désactivé est sans effet : le contenu ne peut pas être réactivé. Le
node a l'état `:disabled` (§ 5.11), sortie statique comprise. Sans bloc `:disabled` sur le node
désactivé le plus extérieur, le moteur le dessine avec son contenu à demi-opacité ; avec un bloc, le
bloc donne son apparence, et son contenu est dessiné tel quel. `enabled` ne s'écrit pas dans un
bloc d'état.

![enabled](images/enabled.svg)

<details>
<summary><code>images/enabled.layout</code></summary>

```
// 640x110: enabled
import "shared/doc.layout";

style save {
    background: primary;
    color: #ffffff;
    :disabled { background: control; color: muted; }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "enabled: true;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Button { text: "Play"; }
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "enabled: false; on the Row"; }
        Row {
            use frame;
            enabled: false;
            gap: 8px;
            align: center;
            Button { text: "Play"; }
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "enabled: false; with :disabled"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Button { use save; text: "Save"; }
            Button { use save; text: "Save"; enabled: false; }
        }
    }
}
```

</details>

### 9.13 `fit`

- **Valeurs** : `contain`, `cover`, `fill`
- **Widgets** : `Image`

Place de l'image dans le rectangle du node, quand leurs proportions diffèrent :

| Valeur | Proportions | Dessin |
|---|---|---|
| `contain` | gardées | image entière, la plus grande possible, centrée ; espace vide sur deux côtés |
| `cover` | gardées | tout le rectangle couvert, image centrée ; ce qui dépasse est coupé |
| `fill` | perdues | image étirée au rectangle |

`contain` et `cover` agrandissent aussi une image plus petite que le rectangle.

![fit](images/fit.svg)

<details>
<summary><code>images/fit.layout</code></summary>

```
// 640x110: fit
import "shared/doc.layout";

$landscape = image("shared/landscape.png");

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "fit: contain;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: contain; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "fit: cover;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: cover; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "fit: fill;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: fill; grow: 1; }
        }
    }
}
```

</details>

### 9.14 `flex`

- **Valeurs** : `grow shrink basis`, ou un nombre écrit seul, `N`
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` et
  `TreeItem`

Shorthand de `flex-grow`, `flex-shrink` et `flex-basis` (§ 5.3), dans une `Row` ou une `Column`.
`flex: N;` équivaut à `flex: N 0 auto;` : les nodes gardent la taille de leur contenu et se
partagent le reste. Avec `flex: N 1 0;`, ils se partagent tout l'espace.

![flex](images/flex.svg)

<details>
<summary><code>images/flex.layout</code></summary>

```
// 640x270: flex
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "A: flex: 1 1 0;  B: flex: 2 1 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex: 1 1 0; }
            Item { text: "B"; tint: $teal; flex: 2 1 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex: 0 0 160px;  B: flex: 1 1 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex: 0 0 160px; }
            Item { text: "B"; tint: $teal; flex: 1 1 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex: 1;  B: flex: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A, longer text"; flex: 1; }
            Item { text: "B"; tint: $teal; flex: 1; }
        }
    }
}
```

</details>

### 9.15 `flex-basis`

- **Valeurs** : longueur (`px`, `dpx`, `%`), `auto`
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` et
  `TreeItem`

Taille sur l'axe principal avant le partage de l'espace libre ou la réduction. `auto` est celle de
`width` ou `height`, sinon celle du contenu.

![flex-basis](images/flex-basis.svg)

<details>
<summary><code>images/flex-basis.layout</code></summary>

```
// 640x190: flex-basis
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "A: flex-basis: 25%;  B: grow: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex-basis: 25%; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex-basis: 200px;  B: flex-basis: auto;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex-basis: 200px; }
            Item { text: "B"; tint: $teal; flex-basis: auto; }
        }
    }
}
```

</details>

### 9.16 `flex-shrink`

- **Valeurs** : nombre
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` et
  `TreeItem`

Part de la réduction quand la place manque, pondérée par la taille de base. Contrairement à CSS, un
node ne rétrécit pas par défaut : il déborde.

![flex-shrink](images/flex-shrink.svg)

<details>
<summary><code>images/flex-shrink.layout</code></summary>

```
// 640x190: flex-shrink
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label {
            use caption;
            text: "A, B: width: 400px;  (B overflows, clipped here by a Scroll)";
        }
        Scroll {
            use frame;
            padding: 0;
            direction: horizontal;
            Row {
                padding: 8px;
                gap: 8px;
                align: center;
                Item { text: "A"; width: 400px; }
                Item { text: "B"; tint: $teal; width: 400px; }
            }
        }
    }
    Column {
        use cell;
        Label {
            use caption;
            text: "A: width: 400px; flex-shrink: 1;  B: width: 400px; flex-shrink: 3;";
        }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; width: 400px; flex-shrink: 1; }
            Item { text: "B"; tint: $teal; width: 400px; flex-shrink: 3; }
        }
    }
}
```

</details>

### 9.17 `font`, `font-name`, `font-size`, `font-style`, `font-weight`

- **Valeurs** : `font` : `[family] [weight] [style] [size]`, dans cet ordre, au moins une partie ;
  `font-name` : famille chargée par l'hôte ; `font-weight` : `regular` ou `bold` ; `font-style` :
  `normal` ou `italic` ; `font-size` : taille (`px`, `dpx`, `em`)
- **Widgets** : tous

Police du node et de ses descendants. Les contrôles (`Button`, `Toggle`, `Combo`, `Slider`,
`TextEdit`) n'en héritent pas : sans valeur écrite, ils prennent celle de la racine virtuelle
(§ 10), comme en CSS. La taille est la hauteur de ligne (§ 14.2), arrondie au pixel de sortie
(§ 7.1). `em` multiplie la taille du parent. Une taille nulle ou négative est ignorée, avec un
avertissement.

`font-weight` et `font-style` choisissent une face de la famille (§ 11.3). Une face que la famille
n'a pas est remplacée par sa face regular, avec un avertissement au dessin ; il n'y a ni gras ni
italique synthétique.

`font` est un shorthand des quatre autres (§ 5.3). Comme en CSS, un poids ou un style qu'il n'écrit
pas revient à `regular` ou `normal`. Une famille ou une taille qu'il n'écrit pas n'est pas écrite :
elle garde une valeur écrite avant lui dans le bloc, sinon son fallback (héritée). Un autre ordre,
une partie répétée ou un symbole inconnu est une erreur au chargement ; `regular`, `bold`, `normal`
et `italic` ne sont donc pas des noms de famille.

```
Label { font: ui 12px; }                 // ui, regular, normal, 12px
Label { font: ui bold italic 12px; }     // ui, bold, italic, 12px
Column {
    font: ui italic 12px;
    Label { font: bold; }                // ui, bold, normal, 12px
    Label { font-weight: bold; }         // ui, bold, italic, 12px
    Label { font: 1.5em; }               // ui, regular, normal, 18px
}
```

![font](images/font.svg)

<details>
<summary><code>images/font.layout</code></summary>

```
// 640x230: font, font-name, font-size, font-style, font-weight
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "font: ui 10px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui 10px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font-size: 32px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font-size: 32px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font-size: 1.5em;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font-size: 1.5em; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "font: ui bold 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui bold 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui italic 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui italic 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui bold italic 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui bold italic 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: mono bold 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: mono bold 20px; }
            }
        }
    }
}
```

</details>

### 9.18 `gap`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Row`, `Column`, `Grid`, `Button`, `Tabs`, `Tree`, `TreeItem`

Espace entre deux enfants visibles ; dans une `Grid`, entre les cellules des deux axes ; dans un
`Button` sans enfants, entre l'icône et le texte ; dans un `Tabs`, entre les places des onglets
dans la barre.

![gap](images/gap.svg)

<details>
<summary><code>images/gap.layout</code></summary>

```
// 640x100: gap
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "gap: 0;"; }
        Row {
            use frame;
            align: center;
            gap: 0;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "gap: 8px;"; }
        Row {
            use frame;
            align: center;
            gap: 8px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "gap: 24px;"; }
        Row {
            use frame;
            align: center;
            gap: 24px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.19 `grow`, `flex-grow`

- **Valeurs** : nombre
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` et
  `TreeItem`

Part de l'espace libre prise sur l'axe principal d'une `Row` ou d'une `Column`. `grow: N;` est un
shorthand de `flex: N 0 auto;` : il remet aussi `flex-shrink` et `flex-basis`.

![grow](images/flex-grow.svg)

<details>
<summary><code>images/flex-grow.layout</code></summary>

```
// 640x190: grow, flex-grow
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "flex-grow: 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: flex-grow: 1;  C: flex-grow: 2;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; flex-grow: 1; }
            Item { text: "C"; tint: $violet; flex-grow: 2; }
        }
    }
}
```

</details>

### 9.20 `icon`

- **Valeurs** : nom d'une icône enregistrée par l'hôte
- **Widgets** : `Icon`, `Button`, `MenuItem`, `Menu`, `TreeItem`

Icône affichée, dessinée avec la couleur de texte. Un `Button` avec enfants n'affiche pas son
`icon`.

![icon](images/widget-icon.svg)

<details>
<summary><code>images/widget-icon.layout</code></summary>

```
// 640x100: Icon
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icons registered by the host"; }
        Row {
            use frame;
            gap: 16px;
            align: center;
            justify: center;
            Icon { icon: play; size: 24px; }
            Icon { icon: pause; size: 24px; }
            Icon { icon: stop; size: 24px; }
            Icon { icon: plus; size: 24px; }
            Icon { icon: close; size: 24px; }
            Icon { icon: search; size: 24px; }
            Icon { icon: star; size: 24px; }
            Icon { icon: home; size: 24px; }
            Icon { icon: music; size: 24px; }
            Icon { icon: bell; size: 24px; }
        }
    }
}
```

</details>

### 9.21 `icon-size`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Button`, `TreeItem`

Taille de l'icône d'un `Button` sans enfants.

![icon-size](images/icon-size.svg)

<details>
<summary><code>images/icon-size.layout</code></summary>

```
// 640x100: icon-size
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icon-size: 8px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 8px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon-size: 13px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 13px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon-size: 20px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 20px; }
        }
    }
}
```

</details>

### 9.22 `image`

- **Valeurs** : `image("path")`, nom d'une image chargée par l'hôte, `null`
- **Widgets** : `Image`

Image affichée. L'écriture seule distingue un fichier d'un nom, sans recherche de l'un à l'autre :

| Écriture | Image |
|---|---|
| `image: image("cover.png");` | fichier |
| `image: $logo;`, avec `$logo = image("logo.png");` | fichier : la variable garde l'image |
| `image: placeholder;`, `image: "placeholder";` | image chargée par l'hôte sous ce nom |
| `image: $track.cover;` | image chargée par l'hôte, dont le nom est lu dans les données |
| `image: null;` | aucune |

Une chaîne est toujours un nom, jamais un chemin : `image: "logo.png";` est l'image chargée sous le
nom `logo.png`. S'il n'y en a pas, le diagnostic suggère `image("logo.png")`.

### 9.23 `items`

- **Valeurs** : tableau des données, de chaînes, de nombres ou de booléens
- **Widgets** : `Combo`

Choix de la liste, dans l'ordre ; un nombre ou un booléen s'affiche comme en JSON. `value` est un
index dans ce tableau, à partir de 0. Avec `markup: true;` sur le `Combo`, les balises de chaque
choix sont lues (§ 9.28).

![items](images/widget-combo.svg)

<details>
<summary><code>images/widget-combo.layout</code></summary>

```
// 640x100: Combo
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 0; width: 120px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 2;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 2; width: 120px; }
        }
    }
}
```

</details>

<details>
<summary><code>images/widget-combo.json</code></summary>

```
{
    "keys": ["C major", "F major", "G major"]
}
```

</details>

### 9.24 `justify`

- **Valeurs** : `start`, `center`, `end`, `space-between`
- **Widgets** : `Row`, `Column`

Répartition de l'espace restant sur l'axe principal. Sans effet si un enfant grandit (`grow`).

![justify](images/justify.svg)

<details>
<summary><code>images/justify.layout</code></summary>

```
// 640x330: justify
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "justify: start;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: center;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: end;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: end;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: space-between;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: space-between;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.25 `length`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Separator`

Taille `auto` le long du trait. Souvent omise : `align: stretch;` du parent la donne.

![length](images/length.svg)

<details>
<summary><code>images/length.layout</code></summary>

```
// 640x90: length
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "length: 30px;"; }
        Row {
            use frame centered;
            Separator { length: 30px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "length: 80px;"; }
        Row {
            use frame centered;
            Separator { length: 80px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "length: 140px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; color: $amber; }
        }
    }
}
```

</details>

### 9.26 `letter-spacing`

- **Valeurs** : nombre, en em
- **Widgets** : `Label`

Espace ajouté entre deux lettres, en facteur de la taille de police : il compte dans la largeur
`auto` et dans la troncature avec « … », et il est dessiné.

### 9.27 `margin`, `margin-*`

- **Propriétés** : `margin`, `margin-top`, `margin-right`, `margin-bottom`, `margin-left`
- **Valeurs** : `all`, `vertical horizontal` ou `top right bottom left`, longueurs (`px`, `dpx`) ;
  une longueur pour un côté
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` et
  `TreeItem`

Espace autour du node, hors de son rectangle. Les marges s'ajoutent, entre elles et au `gap`.
`margin` est un shorthand des quatre côtés (§ 5.3). Dans une `Grid`, l'enfant remplit sa cellule
moins sa marge ; dans un `Stack`, il est placé par son `anchor` dans le `Stack` moins sa marge, et
la marge compte dans la taille du `Stack`. Ignorée sur la racine (§ 7.5).

![margin](images/margin.svg)

<details>
<summary><code>images/margin.layout</code></summary>

```
// 640x120: margin
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "B: margin: 0;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin: 12px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin: 12px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin: 4px 24px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin: 4px 24px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin-left: 40px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin-left: 40px; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.28 `markup`

- **Valeurs** : `true`, `false`
- **Widgets** : `Menu`, `MenuItem`, et tous ceux qui acceptent `tooltip` (§ 9.50)

Avec `true`, les balises `<name>` … `</name>` de `text`, de `items` et de `tooltip` changent
l'apparence d'une partie du texte, un **morceau**. Le texte, souvent lu dans les données, dit quels mots sont mis en
valeur ; les styles du layout disent comment. Fallback `false` : le texte est affiché tel quel. Non
hérité.

```
// data: { "text": "Press <b>Record</b> or <key>Ctrl+R</key>, <big>take 3</big>" }
style key {
    font: mono 12px;
    background: control;
    border: 1dpx border;
    rounding: 3px;
    padding: 0 4px;
}
style big {
    font-size: 20px;
    color: primary;
}

Label { text: $text; markup: true; }
```

**Balises.** Le nom d'une balise est celui d'un style nommé (§ 5.3), sans attributs ni espaces ;
seule `<style …>` contient des propriétés (plus bas). Quatre balises existent sans style ; un style
du même nom les remplace :

| Balise | Équivaut à |
|---|---|
| `<b>` | `font-weight: bold;` |
| `<i>` | `font-style: italic;` |
| `<u>` | `text-decoration: underline;` |
| `<s>` | `text-decoration: line-through;` |

- Les balises s'imbriquent : `<b>very <i>important</i></b>`. Une balise fermante ferme la dernière
  ouverte. Un morceau peut passer par-dessus un `\n`.
- Une balise inconnue, une balise ouvrante jamais fermée, ou une balise fermante qui ne correspond
  pas à la dernière ouverte est affichée telle quelle, avec un avertissement au dessin. Un `<` qui
  ne commence pas une balise (`a < b`) est un caractère ordinaire, sans avertissement.
- `&lt;` donne `<` et `&amp;` donne `&` ; tout autre `&` est un caractère ordinaire.
- Une valeur interpolée fait partie du texte : ses balises sont lues aussi. Un hôte qui insère un
  nom de fichier ou un texte saisi doit en échapper les `&` et les `<`.

**Propriétés dans la balise.** `<style …>` … `</style>` écrit elle-même les propriétés, pour une
apparence qu'aucun style du layout ne prévoit, comme une couleur choisie par les données. Les styles
nommés restent la forme habituelle : ils gardent l'apparence dans le layout.

```
Label { text: "Level <style color: #e04040; font-size: 20px;>-3 dB</style>"; markup: true; }
Label { text: "Level <style color: {$level_color};>{$level} dB</style>"; markup: true; }
```

- Entre `style` et `>`, les propriétés s'écrivent comme dans un style, chacune finie par `;`.
  `style` est un mot-clé : aucun style nommé ne porte ce nom.
- Les valeurs sont littérales (`20px`, `#e04040`, `rgb(224, 64, 64)`, `bold`, `primary`) : ni
  variable, ni calcul, ni `use`. Dans une chaîne du layout, une interpolation peut les insérer.
- Une propriété inconnue, mal écrite ou de valeur fausse est ignorée, avec un avertissement au
  dessin ; les autres s'appliquent.

**Propriétés d'un morceau.** Un morceau prend les valeurs du texte qui l'entoure, puis celles de sa
balise :

| Propriété | Effet sur un morceau |
|---|---|
| `font`, `font-name`, `font-size`, `font-style`, `font-weight` | police ; `em` multiplie la taille du texte qui l'entoure |
| `color` | couleur du texte et de ses décorations |
| `letter-spacing` | espace entre les lettres, en em de la police du morceau |
| `opacity` | multipliée par celle du texte qui l'entoure ; s'applique aussi au cadre |
| `text-decoration` | traits, ajoutés à ceux du texte qui l'entoure (§ 9.46) |
| `background`, `background-color` | fond du cadre, une couleur seulement |
| `border`, `border-*` | bordure du cadre ; une couleur absente est celle du morceau |
| `rounding` | coins du cadre |
| `padding`, `padding-*` | espace entre le texte et le bord du cadre |

Les autres propriétés, les images de fond et les blocs d'état d'un style sont sans effet sur un
morceau : ils sont ignorés, avec un avertissement au dessin. Comme partout, `font` remet à leur
valeur initiale le poids et le style qu'il n'écrit pas : dans `<b><key>R</key></b>`,
`font: mono 12px;` retire le gras.

**Cadre.** Le fond, la bordure, les coins et le padding forment un cadre derrière le texte du
morceau ; celui d'un morceau imbriqué est dessiné par-dessus celui du morceau qui le contient. Il a
la hauteur de la police de son morceau, plus son padding vertical. Comme pour un élément inline en
CSS, son padding horizontal écarte le texte voisin et compte dans la largeur de la ligne, alors que
son padding vertical ne change ni la hauteur de la ligne ni sa position : le cadre peut déborder sur
les lignes voisines et hors du node. La bordure ne prend pas de place (§ 7.2). Un morceau sur
plusieurs lignes a un cadre par ligne, chacun avec son padding et sa bordure. Un morceau imbriqué
n'hérite pas des propriétés du cadre. Un `Label` lui-même n'a pas de cadre : on le met dans un
`Row`.

**Lignes.** Les lignes ne finissent toujours qu'à un `\n`. Les morceaux d'une ligne partagent la
même ligne de base ; la ligne va de la plus haute ascendante à la plus basse descendante de ses
polices, celle du node toujours comprise. `text-align` et `overflow` agissent sur la ligne entière :
le « … » prend l'apparence du morceau qu'il coupe, et ferme son cadre.

**Types.** Tous les types qui ont un `text` lisent ses balises de la même façon. Le texte qui
entoure les morceaux est celui du node : sa police, et sa couleur, celle de ses blocs d'état
comprise (`:hover`, `:checked`…). Hors d'un `Label`, le texte reste sur une seule ligne, centrée
verticalement à sa place, coupée ou non comme sans balises (un `Button` ne coupe pas son texte) ;
un `\n` entre deux morceaux est une espace. Une hauteur donnée par le type ne change pas (`28px`
pour un `Button`, `24px` pour une ligne de menu) : un morceau plus grand demande un `height`. Un
`Toggle` ou un `TreeItem`, de hauteur `auto`, suit sa ligne. Les autres textes (`shortcut`,
`title`, `value` et `placeholder` d'un `TextEdit`) n'ont pas de balises : ils sont affichés tels
quels.

```
Button { text: "Save <key>Ctrl+S</key>"; markup: true; }
TreeItem { text: "Drums <style opacity: 0.6;>{$count} clips</style>"; markup: true; }
```

**Choix.** Avec le `markup` d'un `Combo`, chacun de ses `items` est un texte avec ses propres
balises, affiché de la même façon dans le champ et dans la liste ouverte, sur une seule ligne coupée
par « … ». Une balise ne passe pas d'un choix au suivant. La taille `auto` est celle du choix le
plus large et du plus haut : elle ne dépend pas du choix fait. Les lignes de la liste ont la hauteur
du champ, `22px` par défaut. `$value` reste l'index du choix.

```
// data: { "keys": ["C major", "G major <note>1 sharp</note>", "D major <note>2 sharps</note>"] }
Combo { items: $keys; markup: true; value: $key; on change: set_key($value); }
```

**Infobulle.** Le `markup` d'un node est celui de son `text` ou de ses `items`, et de son `tooltip`,
quel que soit son type ; un node sans `text` ni `items` ne l'a que pour son `tooltip`. Le texte qui entoure les morceaux est
celui de l'infobulle : la police et la couleur du type style `Tooltip`, pas celles du node. Ses
lignes sont celles d'un `Label` (ci-dessus).

```
Icon { icon: play; tooltip: "Play <key>Space</key>\n<i>from the cursor</i>"; markup: true; }
```

Un morceau n'est pas un node : il n'a ni place à lui dans la mise en page, ni identifiant, ni
événement, ni état. Un clic sur lui est un clic sur le node qui le contient.

![markup](images/markup.svg)

<details>
<summary><code>images/markup.layout</code></summary>

```
// 640x200: markup
import "shared/doc.layout";

style key {
    font: mono 12px;
    background: control;
    border: 1dpx border;
    rounding: 3px;
    padding: 0 4px;
}
style big {
    font-size: 24px;
    color: $amber;
}

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "<b>, <i>, <u>, <s>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<b>bold</b> <i>italic</i> <u>under</u> <s>struck</s>"; markup: true; font-size: 14px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "<key>, <big>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "Press <key>Ctrl+R</key>, <big>take 3</big>"; markup: true; font-size: 14px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "<style …>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "Level <style color: #e5534b; font-size: 20px;>-3 dB</style>"; markup: true; font-size: 14px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "two lines, text-align: center;"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<big>Title</big>\n<i>on two lines</i>"; markup: true; text-align: center; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "text too long"; }
            Column {
                use frame;
                justify: center;
                Label { text: "The frame is closed: <key>record the take</key>"; markup: true; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "markup: false;"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<b>bold</b>"; }
            }
        }
    }
}
```

</details>

### 9.29 `min`, `max`

- **Valeurs** : nombre
- **Widgets** : `Slider`

Bornes de la valeur choisie à la souris. `max - min` doit être un multiple de `step` (§ 9.42) :
avec le défaut `step: 1;`, `min: 0.5; max: 10.5;` est valide, `min: 0.5; max: 10;` ne l'est pas.
Quand les trois valeurs sont écrites dans le node, ou sont des défauts que rien d'autre ne peut
changer, un intervalle faux est une erreur au chargement ; sinon c'est un avertissement au dessin,
et `step` est ignoré, puis les bornes si l'intervalle est encore faux.

![min](images/value.svg)

<details>
<summary><code>images/value.layout</code></summary>

```
// 640x100: min, max, value
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 0;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 5;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 10;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 10; }
        }
    }
}
```

</details>

### 9.30 `min-*`, `max-*`

- **Propriétés** : `min-width`, `max-width`, `min-height`, `max-height`
- **Valeurs** : longueur (`px`, `dpx`, `%`)
- **Widgets** : tous, sauf `Overlay`, `Menu` et `MenuItem` ; seulement `min-width` et `max-width`
  pour un `ContextMenu` et un `Tab`, seulement `min-height` et `max-height` pour un `TreeItem`

Bornes de la taille, qu'elle soit écrite, calculée d'après le contenu ou changée par `flex`. Un
`Splitter` les respecte aussi. Dans une `Grid`, elles sont sans effet.

![min-width](images/min-max.svg)

<details>
<summary><code>images/min-max.layout</code></summary>

```
// 640x230: min-width, max-width, min-height, max-height
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "grow: 1; max-width: 120px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; grow: 1; max-width: 120px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "min-width: 120px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; min-width: 120px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "min-height: 45px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; min-height: 45px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "height: 100%; max-height: 30px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; height: 100%; max-height: 30px; }
            }
        }
    }
}
```

</details>

### 9.31 `multiline`

- **Valeurs** : booléen
- **Widgets** : `TextEdit`

Texte sur plusieurs lignes, une par `\n`, sans retour à la ligne automatique ; Entrée insère un saut
de ligne au lieu d'émettre `submit`.

![multiline](images/widget-textedit.svg)

<details>
<summary><code>images/widget-textedit.layout</code></summary>

```
// 640x120: TextEdit
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "multiline: false;"; }
        Row {
            use frame centered;
            TextEdit { value: "Autumn Leaves"; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "multiline: true;"; }
        Row {
            use frame centered;
            TextEdit {
                multiline: true;
                value: "First line\nSecond line";
                width: 180px;
                height: 44px;
            }
        }
    }
}
```

</details>

### 9.32 `opacity`

- **Valeurs** : nombre de 0 à 1
- **Widgets** : `Label`, `Icon`, `Image`

Opacité du texte ou de l'icône, multipliée par celle de sa couleur ; opacité de l'image, multipliée
par celle de ses pixels.

![opacity](images/opacity.svg)

<details>
<summary><code>images/opacity.layout</code></summary>

```
// 640x100: opacity
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "opacity: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 1; }
            Label { text: "Label"; opacity: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.5;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 0.5; }
            Label { text: "Label"; opacity: 0.5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.2;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 0.2; }
            Label { text: "Label"; opacity: 0.2; }
        }
    }
}
```

</details>

### 9.33 `open`, `open-on`

- **Valeurs** : `open` booléen, ou `null` ; `open-on` `right-click`, `click`
- **Widgets** : `open` pour `TreeItem` et `ContextMenu` ; `open-on` pour `ContextMenu`

`open` : état ouvert, gardé par l'hôte. Sans `open`, ou avec `null`, le moteur garde l'état
lui-même, fermé au départ ; avec, l'hôte le garde : l'utilisateur émet seulement `change` avec le
nouvel état, et le node suit quand l'hôte a modifié ses données. Pour un `TreeItem`, ses
sous-éléments montrés (`true`) ou non, changé par un clic sur sa flèche (§ 8.26) ; pour un
`ContextMenu`, son menu ouvert ou non, demandé par le clic sur son parent, fermé par un choix, Échap
ou un appui dehors (§ 7.9).

```
TreeItem { text: $folder.name; open: $folder.open; on change: folder_open($folder.id, $value); }
```

`open-on` : clic sur son parent qui ouvre un `ContextMenu`, le droit (`right-click`) ou le gauche
(`click`), pour un bouton « ⋮ » (§ 7.9).

```
Button { icon: more; ContextMenu { open-on: click; MenuItem { text: "Delete"; on click: remove(); } } }
```

### 9.34 `orientation`

- **Valeurs** : `horizontal`, `vertical`
- **Widgets** : `Separator`

Direction du trait.

![orientation](images/orientation.svg)

<details>
<summary><code>images/orientation.layout</code></summary>

```
// 640x120: orientation
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "orientation: horizontal;"; }
        Row {
            use frame centered;
            Separator { orientation: horizontal; length: 60px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "orientation: vertical;"; }
        Row {
            use frame centered;
            Separator { orientation: vertical; length: 60px; color: $amber; }
        }
    }
}
```

</details>

### 9.35 `overflow`

- **Valeurs** : `ellipsis`, `clip`
- **Widgets** : `Label`

Sort d'une ligne plus large que le node : tronquée avec « … », ou découpée à son rectangle ;
chaque ligne d'un `Label` pour son compte.

![overflow](images/overflow.svg)

<details>
<summary><code>images/overflow.layout</code></summary>

```
// 640x100: overflow
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "overflow: ellipsis;"; }
        Column {
            use frame centered;
            Label { width: 90px; overflow: ellipsis; text: "A text too long for its width"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "overflow: clip;"; }
        Column {
            use frame centered;
            Label { width: 90px; overflow: clip; text: "A text too long for its width"; }
        }
    }
}
```

</details>

### 9.36 `padding`, `padding-*`

- **Propriétés** : `padding`, `padding-top`, `padding-right`, `padding-bottom`, `padding-left`
- **Valeurs** : comme `margin`
- **Widgets** : `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Overlay`, `Dialog`, `Button`, `Toggle`,
  `Combo`, `Slider`, `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`,
  `MenuItem`

Espace entre le bord du node et son contenu, compris dans sa taille `auto`. Il se mesure depuis le
bord extérieur : la bordure ne prend pas de place (§ 7.2). `padding` est un shorthand des quatre
côtés (§ 5.3).

![padding](images/padding.svg)

<details>
<summary><code>images/padding.layout</code></summary>

```
// 640x120: padding
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "padding: 0;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 0;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding: 12px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 12px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding: 4px 24px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 4px 24px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding-left: 40px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding-left: 40px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
}
```

</details>

### 9.37 `placeholder`

- **Valeurs** : chaîne
- **Widgets** : `TextEdit`

Texte affiché à la place d'un texte vide, avec ou sans le focus, jusqu'à la première saisie. Il a la
police du `TextEdit` et la couleur `muted` (§ 11.2), suit `text-align`, et est coupé par « … » s'il
est trop large. Un `\n` commence une ligne en `multiline`, et devient une espace sinon. Ce n'est
jamais la valeur : ni `change` ni `submit` ne le donnent.

![placeholder](images/placeholder.svg)

<details>
<summary><code>images/placeholder.layout</code></summary>

```
// 640x120: placeholder
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: \"\";"; }
        Row {
            use frame centered;
            TextEdit { placeholder: "Search a song…"; value: ""; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: \"Autumn Leaves\";"; }
        Row {
            use frame centered;
            TextEdit { placeholder: "Search a song…"; value: "Autumn Leaves"; width: 180px; }
        }
    }
}
```

</details>

### 9.38 `rounding`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Button`, `Dialog`, `Combo`, `Slider`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`, `MenuItem`, `Image`

Rayon des coins du fond, couleur et images, et d'une bordure uniforme. Il ne découpe pas les
enfants. Dans une `Image`, les coins sont ceux de la partie dessinée, plus petite que le node avec
`contain`.

![rounding](images/rounding.svg)

<details>
<summary><code>images/rounding.layout</code></summary>

```
// 640x110: rounding
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "rounding: 0;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 0;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 6px;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 6px;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 22px;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 22px;
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

### 9.39 `selected`

- **Valeurs** : booléen
- **Widgets** : `TreeItem`

Élément sélectionné par l'hôte : il est dans l'état `:checked`, sinon sa ligne a un fond de la
couleur `primary` (§ 8.26). Le moteur ne le change jamais : l'hôte l'écrit d'après ses données.

```
TreeItem { text: $track.name; selected: $track.id == $selected; on click: select($track.id); }
```

### 9.40 `shortcut`

- **Valeurs** : chaîne
- **Widgets** : `MenuItem`

Texte montré à droite de la ligne d'un `MenuItem`, avec la couleur `muted` (§ 7.9). Il ne fait
qu'afficher les touches : le moteur ne les interprète pas, l'hôte le fait.

```
MenuItem { text: "Undo"; shortcut: "Ctrl+Z"; on click: undo(); }
```

### 9.41 `size`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Icon`

Taille `auto` de l'icône, un carré. Écrites, `width` et `height` l'emportent : l'icône est centrée
dans le node, la plus grande possible.

![size](images/size.svg)

<details>
<summary><code>images/size.layout</code></summary>

```
// 640x110: size
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "size: 16px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 16px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "size: 24px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 24px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "size: 40px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; }
        }
    }
}
```

</details>

### 9.42 `step`

- **Valeurs** : nombre > 0, avec au plus 6 décimales
- **Widgets** : `Slider`

Écart entre deux valeurs. La valeur choisie à la souris est `min` plus un multiple de `step`, et
`max - min` doit être un multiple de `step` (§ 9.29). Le texte du `Slider` montre les décimales de
`step` ou de `min`, le plus grand nombre des deux (`step: 0.25;` montre `0.75`), toujours le même
pendant le glissement ; la valeur envoyée par `change` et `release` y est arrondie (`3 × 0.1` donne
`0.3`). Une valeur donnée par les données (`value: $gain;`) est montrée avec ces décimales, et n'est
réécrite que quand l'utilisateur la change. Une autre valeur est une erreur, ou un avertissement au
dessin si elle vient d'une variable ; le défaut est alors utilisé.

![step](images/step.svg)

<details>
<summary><code>images/step.layout</code></summary>

```
// 640x100: step
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "step: 1;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "step: 0.25;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; step: 0.25; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "step: 0.1;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; step: 0.1; }
        }
    }
}
```

</details>

### 9.43 `stroke`

- **Valeurs** : nombre, sur la grille 24 × 24 de l'icône
- **Widgets** : `Icon`

Épaisseur des traits de l'icône, au moins un pixel de sortie. Les formes pleines ne changent pas.

![stroke](images/stroke.svg)

<details>
<summary><code>images/stroke.layout</code></summary>

```
// 640x110: stroke
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "stroke: 1;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "stroke: 2;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 2; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "stroke: 4;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 4; }
        }
    }
}
```

</details>

### 9.44 `text`

- **Valeurs** : chaîne, ou toute valeur affichée en texte, sauf un tableau ou un objet
- **Widgets** : `Label`, `Button`, `Toggle`, `MenuItem`, `Menu`, `TreeItem`

Texte affiché : une ligne par `\n` dans un `Label` (§ 8.9), une seule ligne dans un `Button`, un
`Toggle`, un `MenuItem` et un `Menu`. L'interpolation le construit d'après les données :
`"{$tempo} BPM"` (§ 3.3). Un `Button` avec enfants n'affiche pas son `text`. Avec `markup: true;`,
ses balises changent l'apparence d'une partie du texte (§ 9.28).

![text](images/widget-label.svg)

<details>
<summary><code>images/widget-label.layout</code></summary>

```
// 640x100: Label
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text too long"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text too long for its width is truncated"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "font, color"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; font: ui 20px; color: $amber; }
        }
    }
}
```

</details>

### 9.45 `text-align`

- **Valeurs** : `left`, `center`, `right`
- **Widgets** : tous

Alignement du texte des `Label`, `Toggle`, `Combo` (liste ouverte comprise), `Slider` et `TextEdit`.
Dans un `TextEdit`, chaque ligne est alignée dans la largeur visible ; une ligne plus large part de
la gauche. Un `Button` ne suit pas l'alignement hérité : il est placé par `content-align`, sauf si
`text-align` est écrit sur le `Button` sans enfants ou dans son style. Dans un `Button` avec
enfants, `text-align` est seulement hérité par eux.

![text-align](images/text-align.svg)

<details>
<summary><code>images/text-align.layout</code></summary>

```
// 640x170: text-align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text-align: left;"; }
        Column {
            use frame;
            text-align: left;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: center;"; }
        Column {
            use frame;
            text-align: center;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: right;"; }
        Column {
            use frame;
            text-align: right;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
}
```

</details>

### 9.46 `text-decoration`

- **Valeurs** : `none`, ou un ou plusieurs parmi `underline`, `overline` et `line-through`
- **Widgets** : `Label`, `Button`, `Toggle`, `MenuItem`, `Menu`, `TreeItem`

Traits dessinés avec le texte, dans sa couleur et son opacité : dessous, dessus ou en travers.

```
Label { text: "Read the manual"; text-decoration: underline; }
Label { text: "Old price"; text-decoration: line-through; }
Label { text: "Both"; text-decoration: underline line-through; }
```

Les traits couvrent toute la largeur du texte, espaces compris, et ne prennent pas de place. Leur
épaisseur est de 1/14 de la taille de police, arrondie au pixel de sortie, d'au moins un pixel. Le
moteur les place, au même endroit dans toutes les sorties : `underline` juste sous la ligne de base,
`overline` en haut de la ligne de texte, `line-through` à mi-hauteur des minuscules.

Fallback `none`. Non hérité par les autres nodes, mais dans un texte avec `markup` (§ 9.28), les
traits du node, puis ceux de chaque balise, s'ajoutent : chacun garde la couleur et l'épaisseur du
texte qui l'écrit, et `none` dans un style ne retire rien.

![text-decoration](images/text-decoration.svg)

<details>
<summary><code>images/text-decoration.layout</code></summary>

```
// 640x100: text-decoration
import "shared/doc.layout";

component Case($decoration) {
    Column {
        use cell;
        Label { use caption; text: $decoration; }
        Column {
            use frame;
            align: center;
            justify: center;
            Label { text: "Example text"; text-decoration: $decoration; font-size: 16px; }
        }
    }
}

Row #main {
    use page;
    Case { decoration: none; }
    Case { decoration: underline; }
    Case { decoration: overline; }
    Case { decoration: line-through; }
}
```

</details>

### 9.47 `thickness`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : `Separator`, `Splitter`

Épaisseur du trait d'un `Separator` ; largeur de la zone à saisir d'un `Splitter`, dont le trait
garde son épaisseur.

![thickness](images/thickness.svg)

<details>
<summary><code>images/thickness.layout</code></summary>

```
// 640x110: thickness
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Separator: thickness: 1px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; thickness: 1px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Separator: thickness: 4px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; thickness: 4px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Splitter: thickness: 24px;"; }
        Row {
            use frame;
            Item { text: "A"; width: 60px; }
            Splitter { thickness: 24px; color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
}
```

</details>

### 9.48 `title`

- **Valeurs** : chaîne
- **Widgets** : `Dialog`, `Tab`

Texte de la barre de titre d'un `Dialog`, ou de la place d'un `Tab` dans la barre, tronqué s'il est
trop long.

![title](images/title.svg)

<details>
<summary><code>images/title.layout</code></summary>

```
// 640x150: title, title-background
import "shared/doc.layout";

Row #main {
    Dialog {
        title: "Mixer";
        anchor: left;
        x: 16px;
        width: 290px;
        on close: click();
        Label { text: "title: \"Mixer\";"; }
    }
    Dialog {
        title: "Mixer";
        title-background: $blue;
        anchor: right;
        x: -16px;
        width: 290px;
        Label { text: "title-background: blue;"; }
    }
}
```

</details>

### 9.49 `title-background`

- **Valeurs** : couleur (§ 11.1)
- **Widgets** : `Dialog`

Fond de la barre de titre.

![title-background](images/title.svg)

<details>
<summary><code>images/title.layout</code></summary>

```
// 640x150: title, title-background
import "shared/doc.layout";

Row #main {
    Dialog {
        title: "Mixer";
        anchor: left;
        x: 16px;
        width: 290px;
        on close: click();
        Label { text: "title: \"Mixer\";"; }
    }
    Dialog {
        title: "Mixer";
        title-background: $blue;
        anchor: right;
        x: -16px;
        width: 290px;
        Label { text: "title-background: blue;"; }
    }
}
```

</details>

### 9.50 `tooltip`

- **Valeurs** : chaîne
- **Widgets** : tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu` et `MenuItem`

Texte de l'infobulle du node, montrée quand le pointeur reste dessus (§ 8.24). Une chaîne vide n'en
montre aucune : `tooltip: $hint;` ou un `if` la rendent conditionnelle. Un `\n` commence une
nouvelle ligne. Avec `markup: true;` sur le node, ses balises sont lues (§ 9.28).

### 9.51 `value`

- **Valeurs** : booléen (`Toggle`), index (`Combo`, `Tabs`), nombre (`Slider`), chaîne (`TextEdit`)
- **Widgets** : `Toggle`, `Combo`, `Slider`, `TextEdit`, `Tabs`

Valeur affichée. Le widget ne la garde pas : un changement part vers l'hôte par `on change`, et
s'affiche quand l'hôte a modifié ses données. Un `TextEdit` garde le texte en cours de saisie tant
qu'il a le focus, sauf après un `submit` (§ 8.22). Un `Tabs` sans `value` garde
lui-même son onglet choisi (§ 8.21).

![value](images/value.svg)

<details>
<summary><code>images/value.layout</code></summary>

```
// 640x100: min, max, value
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 0;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 5;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 10;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 10; }
        }
    }
}
```

</details>

### 9.52 `visible`

- **Valeurs** : expression (§ 5.5)
- **Widgets** : tous, sauf `ContextMenu`

Un node invisible n'est ni dessiné ni survolé, et n'occupe pas de place. Elle ouvre un `Overlay` ou
un `Dialog`. À la différence de `if`, le node reste dans l'arbre : ses propriétés sont évaluées.

![visible](images/visible.svg)

<details>
<summary><code>images/visible.layout</code></summary>

```
// 640x100: visible
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "B: visible: true;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: visible: false;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; visible: false; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.53 `width`, `height`

- **Valeurs** : longueur (`px`, `dpx`, `%`), `auto`
- **Widgets** : tous, sauf `Overlay`, `ContextMenu` et `Tab` ; seulement `height` pour un `Menu`,
  un `MenuItem` et un `TreeItem`

Taille du node, `padding` compris et `margin` exclue. `auto` est la taille du contenu (§ 7.4). `%`
se rapporte à la taille intérieure du parent sur le même axe ; dans un `Dialog` ou un `Overlay`,
voir § 7.7 et § 7.8. Dans une `Row` ou une `Column`, `flex-basis` l'emporte sur la taille de l'axe
principal, et `align: stretch;` remplit l'autre axe quand la taille est `auto`. Dans une `Grid`, la
cellule donne la taille. Ignorée sur la racine (§ 7.5).

![width](images/width-height.svg)

<details>
<summary><code>images/width-height.layout</code></summary>

```
// 640x230: width, height
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "width: auto; height: auto;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "width: 120px; height: 50px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; width: 120px; height: 50px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "width: 50%;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; width: 50%; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "height: 100%;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; height: 100%; }
            }
        }
    }
}
```

</details>

### 9.54 `x`, `y`

- **Valeurs** : longueur (`px`, `dpx`)
- **Widgets** : enfant d'un `Stack`, `Dialog`

Décalage par rapport à la place donnée par `anchor`, vers la droite et vers le bas. Les valeurs
négatives sont permises.

![x](images/x-y.svg)

<details>
<summary><code>images/x-y.layout</code></summary>

```
// 640x130: x, y
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "anchor: top-left;"; }
        Stack {
            use frame;
            Item { text: "A"; anchor: top-left; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "x: 40px; y: 20px;"; }
        Stack {
            use frame;
            Item { text: "A"; x: 40px; y: 20px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "anchor: bottom-right; x: -40px;"; }
        Stack {
            use frame;
            Item { text: "A"; anchor: bottom-right; x: -40px; }
        }
    }
}
```

</details>

### 9.55 `zoom`

- **Valeurs** : nombre
- **Widgets** : tous, sauf `ContextMenu`, `Menu` et `MenuItem`, qui suivent celui du parent du menu,
  `Tab`, qui suit celui de son `Tabs`, et `TreeItem`, qui suit celui de son `Tree`

Facteur sur les `px` et les polices du node et de ses descendants. Les facteurs se multiplient d'un
node à ses descendants. Les longueurs en `dpx` ne le suivent pas.

![zoom](images/zoom.svg)

<details>
<summary><code>images/zoom.layout</code></summary>

```
// 640x130: zoom
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "zoom: 0.75;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 0.75;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "zoom: 1;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 1;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "zoom: 1.5;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 1.5;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
}
```

</details>

## 10. Fallbacks

Une propriété que rien n'écrit sur un nœud (type style, style nommé, bloc du nœud, bloc d'état)
prend son **fallback**, donné par le type du nœud. Toute propriété de tout type en a un, écrit
explicitement, même quand il paraît évident ; le moteur n'a aucune valeur implicite. Un fallback
est l'un de :

- une valeur, celle du type : `28px` pour la `height` d'un `Button` ;
- `inherited` : la valeur du nœud parent, écrite sur lui ou venant elle-même de son fallback. Le
  parent d'un `Dialog` ou d'un `Overlay` est le nœud dans lequel il est écrit ; celui de la racine
  est la racine virtuelle ;
- `default` : la valeur de la racine virtuelle.

La **racine virtuelle** n'est pas dessinée et n'a pas de fallback : elle a une valeur pour chaque
propriété, donnée par la colonne *racine virtuelle* du tableau ci-dessous, sauf `font-name` et
`font-size`, qui sont la police par défaut enregistrée par l'hôte (§ 11.3) ; la colonne donne ceux
du moteur C++. Une couleur du tableau qui est un nom (`foreground`, `control`, `border`) est une
couleur du moteur (§ 11.2). Une valeur donnée par un type l'emporte sur la valeur héritée, comme en
CSS : la `color` d'un `Separator` est `border`, quelle que soit la couleur de son parent, et un
contrôle prend la `color` et la police de la racine virtuelle plutôt que celles de son parent ;
`text-align` reste hérité.

Le tableau donne le fallback de chaque propriété pour chaque type builtin ; une case vide est une
propriété que le type n'accepte pas (§ 9). Les propriétés sont celles que garde un nœud : un
shorthand n'a pas de fallback à lui (`font`, `flex`, `grow`, `background`), et un côté de `margin`,
`padding` ou
`border` sans valeur prend celle du shorthand.

| Propriété | racine virtuelle | `Button` | `Column` | `Combo` | `ContextMenu` | `Dialog` | `Grid` | `Icon` | `Image` | `Label` | `Menu` | `MenuItem` | `Overlay` | `Row` | `Scroll` | `Separator` | `Slider` | `Spacer` | `Splitter` | `Stack` | `Tab` | `Tabs` | `TextEdit` | `Toggle` | `Tooltip` | `Tree` | `TreeItem` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `align` | `stretch` |  | `default` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `anchor` | `top-left` | `default` | `default` | `default` |  | `center` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `background-color` | `rgb(0, 0, 0, 0)` | `control` | `default` |  | `control` | `background` | `default` |  |  |  | `default` | `default` | `rgb(0, 0, 0, 0.5)` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `background` | `default` | `default` |
| `background-image` | `null` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-origin` | `padding-box` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-position-x` | `0%` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-position-y` | `0%` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-repeat` | `repeat` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-size` | `auto` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `border` | `0` | `1dpx border` | `default` | `1dpx border` | `1dpx border` | `1dpx border` | `default` |  |  |  |  |  |  | `default` | `default` |  | `1dpx border` |  |  | `default` | `default` | `default` | `1dpx border` |  | `1dpx border` | `default` | `default` |
| `box-color` | `primary` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |
| `cell-height` | `0` |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `checked` | `null` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `color` | `foreground` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `border` | `default` | `inherited` | `border` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `columns` | `1` |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `content-align` | `center` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `direction` | `vertical` |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |
| `enabled` | `true` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `fit` | `contain` |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `flex-basis` | `auto` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `flex-grow` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `flex-shrink` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `font-name` | `ui` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-size` | `14px` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-style` | `normal` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-weight` | `regular` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `gap` | `0` | `5px` | `default` |  |  |  | `default` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  | `default` |  |  |  | `default` | `4px` |
| `height` | `auto` | `28px` | `default` | `22px` |  | `default` | `default` | `default` | `default` | `default` | `24px` | `24px` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` | `default` |
| `icon` | `null` | `default` |  |  |  |  |  | `default` |  |  | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `icon-size` | `13px` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `image` | `null` |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `items` | `null` |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `justify` | `start` |  | `default` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `length` | `0` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |
| `letter-spacing` | `0` |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |
| `margin` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `markup` | `false` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `max` | `100` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `max-height` | `null` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` |
| `max-width` | `null` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |
| `min` | `0` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `min-height` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` |
| `min-width` | `0` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |
| `multiline` | `false` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |
| `opacity` | `1` |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `open` | `null` |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `open-on` | `right-click` |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `orientation` | `horizontal` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |
| `overflow` | `ellipsis` |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `padding` | `0` | `0 8px` | `default` | `0 5px` | `4px` | `14px` | `default` |  |  |  | `0 8px` | `0 8px` | `default` | `default` | `default` |  | `0 5px` |  |  | `default` | `4px 12px` | `default` | `3px 5px` | `0 5px` | `4px 8px` | `default` | `2px 4px` |
| `placeholder` | `""` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |
| `rounding` | `0` | `6px` | `default` | `6px` | `4px` | `8px` | `default` |  | `default` |  | `3px` | `3px` |  | `default` | `default` |  | `3px` |  |  | `default` | `default` | `default` | `3px` |  | `4px` | `default` | `3px` |
| `selected` | `false` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `shortcut` | `""` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `size` | `16px` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `step` | `1` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `stroke` | `2` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `text` | `""` | `default` |  |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `default` |
| `text-align` | `left` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` |
| `text-decoration` | `none` | `default` |  |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `default` |
| `thickness` | `1px` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `8px` |  |  |  |  |  |  |  |  |
| `title` | `""` |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |
| `title-background` | `control` |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `tooltip` | `""` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `value` | `null` |  |  | `0` |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  | `default` | `""` | `false` |  |  |  |
| `visible` | `true` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `width` | `auto` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `x` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `y` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `zoom` | `1` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |

## 11. Couleurs, polices, icônes et images

### 11.1 Couleurs

| Écriture | Sens |
|---|---|
| `#rrggbb` | rouge, vert et bleu en hexadécimal, opaque |
| `#rrggbbaa` | de même, avec l'opacité, de `00` à `ff` |
| `rgb(r, g, b)` | `r`, `g` et `b` de 0 à 255, opaque |
| `rgb(r, g, b, a)` | de même, avec l'opacité, de 0 (transparent) à 1 (opaque), comme en CSS |
| `lighten(c, n)` | couleur `c` rapprochée du blanc de `n`, un pourcentage : `0%` ne change rien, `100%` donne le blanc |
| `darken(c, n)` | de même, vers le noir |
| `mix(c1, c2, n)` | mélange de `c1` et `c2`, avec `n` (un pourcentage) de `c2` |
| `contrast(c)` | couleur d'un texte sur `c` : blanc si son rapport de contraste avec `c` dépasse 4,5, sinon noir |
| `control` | une des six couleurs du moteur (§ 11.2) |
| `$accent` | variable dont la valeur est une couleur |

![colors](images/colors.svg)

<details>
<summary><code>images/colors.layout</code></summary>

```
// 640x110: colors
import "shared/doc.layout";

$accent = #f2a541;

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "#4c8df6"; }
        Row {
            use frame;
            Row { grow: 1; background: #4c8df6; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "#4c8df680"; }
        Row {
            use frame;
            Row { grow: 1; background: #4c8df680; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rgb(76, 141, 246)"; }
        Row {
            use frame;
            Row { grow: 1; background: rgb(76, 141, 246); rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rgb(…, 0.5)"; }
        Row {
            use frame;
            Row { grow: 1; background: rgb(76, 141, 246, 0.5); rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "$teal"; }
        Row {
            use frame;
            Row { grow: 1; background: $teal; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "$accent"; }
        Row {
            use frame;
            Row { grow: 1; background: $accent; rounding: 3px; }
        }
    }
}
```

</details>

Les arguments de `rgb(…)` sont des expressions (arithmétique permise, comme entre parenthèses) :
`rgb(242, 165, 65, 0.8)`, `rgb($r, $g, $b, $alpha)`. Une valeur hors limites est ramenée dans
l'intervalle, avec un avertissement. Les écritures courtes (`#rgb`) sont une erreur au
chargement, comme un nom qui n'est pas une couleur du moteur.

`lighten`, `darken`, `mix` et `contrast` calculent une couleur à partir d'autres : les nuances d'un
thème se déduisent de quelques couleurs. Ce sont les seules fonctions de calcul. Leurs arguments
sont aussi des expressions : une couleur est n'importe quelle écriture de ce tableau, une couleur
lue dans le scope global ou le résultat d'une autre fonction (`darken(mix($accent, control, 30%),
10%)`) ; la quantité est un pourcentage, de `0%` à `100%`. `lighten` et `darken` déplacent la
luminosité d'OKLCH, où des pas égaux paraissent égaux, et gardent la teinte et l'opacité ; la chroma
est réduite quand aucune couleur RVB ne l'a. `mix` mélange les composantes rouge, verte et bleue et
l'opacité. Avec une couleur du moteur, le résultat suit les couleurs données au moteur (§ 11.2) :
`lighten(control, 10%)` est plus clair que le fond d'un `Button`, quel que soit le thème. `contrast`
donne le blanc si son rapport de contraste avec `c` (WCAG) dépasse 4,5, le seuil de WCAG pour un
texte, sinon le noir. Sous 4,5 pour le blanc, le noir est toujours le plus lisible. L'opacité de `c`
est ignorée : sur une couleur translucide, la couleur vue dépend de ce qui est derrière, et le
résultat peut ne pas être le plus lisible. Les textes de l'image ci-dessous l'utilisent.

![color-functions](images/color-functions.svg)

<details>
<summary><code>images/color-functions.layout</code></summary>

```
// 640x110: color functions
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "lighten($blue, 30%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: lighten($blue, 30%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(lighten($blue, 30%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "darken($blue, 30%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: darken($blue, 30%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(darken($blue, 30%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "mix($blue, $red, 50%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: mix($blue, $red, 50%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(mix($blue, $red, 50%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "lighten(control, 20%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: lighten(control, 20%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(lighten(control, 20%)); }
            }
        }
    }
}
```

</details>

Au chargement, un nom qui n'est pas une couleur du moteur, ou une quantité dont l'unité est connue
et n'est pas `%`, est une erreur. Au dessin, une quantité hors limites est ramenée dans
l'intervalle, avec un avertissement ; un argument qui n'est pas une couleur, ou une quantité qui
n'est pas un pourcentage, donne un avertissement et la couleur par défaut.

Une couleur lue dans le scope global est une chaîne `"#rrggbb"`, `"#rrggbbaa"`,
`"rgb(r, g, b)"`, `"rgb(r, g, b, a)"` ou le nom d'une couleur du moteur ; sinon, avertissement et
couleur par défaut. Dans la chaîne, les arguments de `rgb(…)` sont des nombres, pas des
expressions ; une valeur hors limites est ramenée dans l'intervalle, avec un avertissement. Les
fonctions ne sont pas lues dans une chaîne.

```
$accent = #4c8df6;

style primary {
    background: $accent;
    border: 1dpx rgb(255, 255, 255, 0.3);
    color: #ffffff;
    :hover { background: lighten($accent, 15%); }
    :pressed { background: darken($accent, 15%); }
}

style quiet { background: mix(control, background, 50%); }

Label { text: "Playing"; color: ($playing ? primary : muted); }
```

**Propriétés.** `color` est la couleur du texte, des icônes et d'une bordure écrite sans couleur ;
elle est héritée, sauf par `Separator` et `Splitter`. `background`, `border` et `title-background`
ne le sont pas : avec leur fallback (§ 10), un conteneur est transparent et sans bordure.

### 11.2 Couleurs du moteur

Le moteur a six couleurs, nommées par leur rôle. Leurs noms sont les seuls noms de couleurs du
langage : un fichier les écrit comme une couleur (`background: control;`), et le moteur s'en sert
dans les fallbacks des propriétés (§ 10) et pour les parties qu'il dessine sans propriété (flèche
d'un `Combo`, barres de défilement…). Toute autre couleur s'écrit par sa valeur ou par une variable
(`$accent = #f2a541;`), dans un fichier que les layouts importent si plusieurs la partagent.

L'hôte donne les valeurs des six couleurs à la création du moteur ; sans elles, ce sont celles de la
dernière colonne, les couleurs sombres de Dear ImGui. Elles ne changent plus ensuite : d'autres
couleurs demandent un autre moteur.

| Nom | Usage | Défaut |
|---|---|---|
| `background` | fond de la fenêtre d'`Engine::run()`, d'un `Dialog` et d'une infobulle | `#0f0f0f` |
| `foreground` | `color` de la racine virtuelle, héritée par les nœuds | `#ffffff` |
| `control` | fond d'un `Button`, d'un `Combo` et de sa liste, d'un `ContextMenu` ; barre de titre d'un `Dialog` | `#23456d` |
| `border` | bordure d'un `Button`, d'un `Dialog`, d'un `ContextMenu`, d'une infobulle, d'un `Combo` et de sa liste, d'un `Slider` et d'un `TextEdit` ; trait sous la barre d'un `Tabs` ; `Separator`, `Splitter` ; éléments survolé et choisi d'un `Combo` ; `Menu` et `MenuItem` en surbrillance ; barres de défilement | `#3f3f48` |
| `primary` | case cochée d'un `Toggle` ; `TextEdit` avec le focus : bordure, et sélection à 35 % ; marque du `Tab` choisi ; `TreeItem` sélectionné, à 30 % | `#4296fa` |
| `muted` | flèche d'un `Combo`, triangles d'un `Slider`, `placeholder` d'un `TextEdit`, croix d'un `Dialog`, flèche d'un `TreeItem`, chevron d'un `Menu`, `shortcut` d'un `MenuItem` ; `Splitter` et barre de défilement survolés | `#808080` |

![colors of the engine](images/theme-colors.svg)

<details>
<summary><code>images/theme-colors.layout</code></summary>

```
// 640x170: colors of the engine
import "shared/doc.layout";

component Swatch($name, $color) {
    Column {
        use cell;
        Label { use caption; text: $name; }
        Row { flex: 1 1 0; background: $color; border: 1px border; rounding: 4px; }
    }
}

Column #main {
    use page;
    Row {
        use line;
        Swatch { name: "background"; color: #0f0f0f; }
        Swatch { name: "foreground"; color: #ffffff; }
        Swatch { name: "control"; color: #23456d; }
    }
    Row {
        use line;
        Swatch { name: "border"; color: #3f3f48; }
        Swatch { name: "primary"; color: #4296fa; }
        Swatch { name: "muted"; color: #808080; }
    }
}
```

</details>

Le cadre d'un `Toggle` non coché est la couleur du texte du node, à 40 % d'opacité : il suit
`color`. Les fonds, les bordures, `color`, `box-color` et `title-background` se changent par les
propriétés des widgets qui les acceptent, ceux des infobulles par le type style `Tooltip`. Un bloc
d'état remplace la bordure d'un `TextEdit` avec le focus (`:focus`), la marque d'un `Tab` et la
sélection d'un `TreeItem` (`:checked`), et le fond d'un `Menu` ou d'un `MenuItem` en surbrillance
(`:hover`). Les autres couleurs ne se changent que par les couleurs du moteur : fond d'un `Combo` et
parties qu'aucune propriété ne donne (flèches, croix, barres de défilement…).

Un layout change l'apparence d'un type par un type style, et celle d'un node par un style nommé ou
une propriété (§ 5.3). Les styles partagés par une application vont dans un fichier que ses layouts
importent :

```
$accent = #f2a541;

style Button {
    background: #2a2e35;
    :hover { background: #343a42; }
}

style Toggle {
    color: $accent;
}
```

En C++, les six couleurs sont un `sle::ThemeOptions`, donné au constructeur du moteur :

```cpp
sle::Engine engine;   // colors of Dear ImGui
sle::Engine light(sle::ThemeOptions{
    .background = sle::Colors::White,
    .foreground = sle::Colors::Gray900,
    .control = sle::Colors::Gray200,
    .border = sle::Colors::Gray300,
});
```

### 11.3 Polices, icônes et images

Avant le chargement, l'hôte charge les polices et enregistre la police par défaut et les icônes
(nom et formes sur une grille 24 × 24, utilisées par `icon`). Le langage ne prédéfinit aucun de ces
noms : un nom écrit qui n'est pas chargé ou enregistré est une erreur au chargement.

- Une **famille**, nom utilisé par `font` et `font-name`, regroupe jusqu'à quatre **faces** :
  regular, bold, italic et bold italic, chacune tirée d'un fichier de police, et des **polices de
  repli**, qui donnent les caractères absents de ses faces (♭, ♯…). L'hôte charge une face par
  appel, depuis un fichier ou depuis des octets en mémoire, avec sa famille, son poids et son
  style, ou comme repli de la famille. Une face chargée à nouveau remplace la précédente.
- Une famille a une face regular, les autres faces sont facultatives (§ 9.17). Une famille sans face
  regular est une erreur au chargement du layout qui la nomme.
- `regular`, `bold`, `normal` et `italic` ne sont pas des noms de famille : charger une face sous
  l'un d'eux échoue.
- La **police par défaut** est la famille et la taille de la racine virtuelle, héritées par la
  racine et ses descendants, dans sa face regular.

Le moteur utilise lui-même l'icône `chevron`, flèche d'un `Combo`, et l'icône `close`, croix d'un
`Dialog`, remplacée par deux traits si elle manque. Le moteur C++ a la famille `ui` en 14 px, dont
la face regular est la police vectorielle embarquée dans Dear ImGui, et l'icône `chevron`. Charger
une face renvoie `false`, avec un diagnostic, si le fichier ne peut pas être lu ou n'est pas une
police TrueType :

```cpp
engine.load_font_file("Inter-Regular.ttf", {.family = "ui"});
engine.load_font_file("Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold});
engine.load_font_file("Inter-Italic.ttf", {.family = "ui", .style = sle::FontStyle::Italic});
engine.load_font_data(symbols_ttf, {.family = "ui", .fallback = true}, "symbols");
engine.default_font("ui", 14);
engine.icon("play", play);
```

Une **image** vient de l'un de ces deux endroits :

- **Fichier**, `image("path")` dans le layout. Le chemin est relatif au fichier qui contient cette
  écriture, même quand une variable ou un paramètre de composant porte la valeur ailleurs. Il est
  cherché comme un import (§ 5.7) : à côté de ce fichier, dans l'arborescence mémoire de l'hôte,
  puis dans ses dossiers d'import. C'est une chaîne sans interpolation, pour que le fichier soit lu
  et décodé au chargement : un fichier trouvé nulle part ou qui n'est pas une image correcte est une
  erreur, à la place de l'écriture. Un fichier utilisé plusieurs fois n'est lu qu'une fois.
- **Hôte**, sous un nom. Un nom écrit dans le layout doit être chargé avant lui, comme une icône :
  un nom inconnu est une erreur au chargement. Un nom lu dans les données peut être chargé à tout
  moment, même après le layout ; un nom inconnu est un avertissement au dessin, et rien n'est
  dessiné. Une image chargée à nouveau sous le même nom remplace la précédente, dès le dessin
  suivant.

Le format est PNG, avec ou sans transparence. L'hôte charge une image depuis un fichier ou depuis
des octets en mémoire ; cela renvoie `false`, avec un diagnostic, si elle ne peut pas être lue ou
décodée :

```cpp
engine.load_image_file("placeholder", "placeholder.png");
engine.load_image_data("cover-12", png_bytes);
```

Les illustrations de ce document ont l'hôte de démonstration, dont les polices, les icônes et les
couleurs sont listées dans [examples/README.md](../examples/README.md).

### 11.4 Couleurs calculées depuis huit d'entre elles

`ThemeOptions::CreateTheme(colors, mode)` calcule les six couleurs du moteur depuis huit couleurs et
un mode, sombre ou clair, avec les règles de Bootstrap 5.3 :

| Couleur | Défaut | Couleur | Défaut |
|---|---|---|---|
| `primary` | `#0d6efd` | `warning` | `#ffc107` |
| `secondary` | `#6c757d` | `danger` | `#dc3545` |
| `success` | `#198754` | `light` | `#f8f9fa` |
| `info` | `#0dcaf0` | `dark` | `#212529` |

Seules `primary`, `light` et `dark` servent pour l'instant. Le pourcentage est la part de `dark`
dans un mélange de `light` et de `dark` :

| Couleur du moteur | Sombre | Clair |
|---|---|---|
| `background` | `dark` | blanc |
| `foreground` | 11 % | `dark` |
| `control` | 90 % | 6 % |
| `border` | 80 % | 11 % |
| `primary` | `primary` | `primary` |
| `muted` | `foreground`, opacité 75 % | `foreground`, opacité 75 % |

```cpp
const sle::ThemeColor colors = {
    .primary = sle::Color::rgb(0x7C3AED),
    .dark = sle::Color::rgb(0x1E1833),
};
sle::Engine engine(sle::ThemeOptions::CreateTheme(colors, sle::ColorMode::Light));
```

## 12. Événements

### 12.1 Liste des événements

| Événement | Widgets | Quand | `$value` |
|---|---|---|---|
| `change` | `Combo` | choix dans la liste | index, entier |
| `change` | `ContextMenu` | menu ouvert ou fermé, demandé avec `open` (§ 7.9) | état ouvert, booléen |
| `change` | `Slider` | appui, chaque mouvement | nombre |
| `change` | `Splitter` | chaque mouvement | taille en px, nombre |
| `change` | `Tabs` | clic sur un autre onglet que celui choisi | index, entier |
| `change` | `TextEdit` | chaque modification | chaîne |
| `change` | `Toggle` | clic | booléen |
| `change` | `TreeItem` | clic sur sa flèche, double clic sur sa ligne | nouvel état ouvert, booléen |
| `click` | tous, sauf `Overlay`, `Dialog`, `ContextMenu` et `Menu` | bouton gauche relâché sur le node appuyé | |
| `close` | `Dialog` | croix de la barre de titre (§ 7.8) | |
| `close` | `Overlay` | Échap ou backdrop (§ 7.7) | |
| `double-click` | tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu` et `MenuItem` | second appui du bouton gauche | |
| `release` | `Slider` | fin du glisser | nombre |
| `right-click` | tous, sauf `Overlay`, `Dialog`, `ContextMenu`, `Menu` et `MenuItem` | bouton droit relâché sur le node appuyé | |
| `submit` | `TextEdit` | touche Entrée, sauf `multiline` | chaîne |

Un composant ajoute ceux de ses paramètres `event` (§ 5.4), et un widget enregistré ceux qu'il
déclare (§ 13.5). Les événements n'existent qu'avec une sortie interactive. Un événement inconnu du
type est une erreur au chargement.

### 12.2 Valeurs passées à l'hôte

Un handler appelle une action (§ 13.3) avec n'importe quelles expressions : `$value`, variables,
variables de boucle, champs des données, littéraux, calculs. `$value` est la valeur de l'événement
(§ 12.1) ; elle est `null` si l'événement n'en a pas.

```
for $track, $i in $tracks {
    Row {
        Toggle { text: $track.name; value: $track.muted; on change: mute($i, $value); }
        Slider { max: 100; value: $track.volume; on change: volume($i, ($value / 100)); }
        Button { text: "Remove"; on click: remove($track.id); }
    }
}
```

En C++, les types des paramètres de la lambda sont comparés à ceux des arguments, au chargement
quand ils y sont connus :

```cpp
engine.on("mute", [&](int track, bool muted) { … });
engine.on("volume", [&](int track, float volume) { … });
engine.on("remove", [&](const std::string& id) { … });
```

| Argument | Paramètres C++ acceptés |
|---|---|
| booléen | `bool` |
| entier, comme l'index d'un `Combo` | type entier qui le contient, flottant |
| nombre décimal | flottant |
| chaîne | `std::string`, par valeur ou `const std::string&` |

Le `$value` d'un `Slider` ou d'un `Splitter`, écrit seul, est un nombre décimal même si sa valeur
est entière : un paramètre entier est refusé au chargement. Un nombre avec une unité, une couleur,
un symbole, un tableau ou un objet n'est pas un argument (§ 13.3). Une action dont un argument est
de mauvais type à l'exécution n'est pas appelée, avec un avertissement.

### 12.3 Node qui reçoit un clic

Un clic remonte du node sous le pointeur vers ceux qui le contiennent, et s'arrête au premier qui le
**consomme** : un seul handler s'exécute au plus. Un node consomme un clic s'il a un handler pour
lui ; clic gauche et double clic vont ensemble, le clic droit à part. Un `Button`, un `Tab`, un
`TreeItem` et un contrôle (`Toggle`, `Combo`, `Slider`, `TextEdit`, `Splitter`) consomment tous les
clics, même sans handler. Un clic dans la page d'un `Tab` remonte à son `Tabs` sans passer par le
`Tab` (§ 8.20), et un clic dans un sous-élément d'un `TreeItem` remonte au `Tree` sans passer par
l'élément (§ 8.26). Un node qui a un `ContextMenu` consomme le clic qui ouvre son menu, le droit,
ou le gauche avec `open-on: click` (§ 7.9). Un bloc d'état ne consomme rien. Un node désactivé (§ 9.12) arrête le clic sans effet, sauf le
clic gauche sur un `TextEdit`, qui lui donne seulement le focus pour la sélection.

Un clic ne sort pas d'un `Dialog` ni d'un `Overlay` : il ne va ni à ce qui est dessous, ni au node
où il est écrit.

Dans un `Stack`, un enfant cache au pointeur ceux qui sont derrière lui là où il a un `Button`, un
contrôle, un fond, un handler, un bloc d'état ou un `tooltip`, ou là où il est désactivé. Ailleurs
(`Label`, `Icon`, conteneur transparent), il laisse passer le pointeur.

### 12.4 Ordre des événements

Les événements d'une frame sont passés à l'hôte après son dessin, dans l'ordre où ils se sont
produits (§ 13.3). Sur un même node :

- `Slider` : `change` à l'appui et à chaque mouvement, puis `release` et `click` ;
- `TextEdit` : `change`, puis `submit` ;
- `Toggle` : `change`, puis `click` ;
- `Tab` : `change` de son `Tabs`, puis `click` du `Tab` ;
- double clic : `click`, `double-click` au second appui, puis `click` à son relâchement ;
- node qui a un `ContextMenu` : `click` ou `right-click`, puis son menu s'ouvre à la frame
  suivante, avec `change` du `ContextMenu` (§ 7.9) ;
- `MenuItem` choisi : son `click`, puis `change` de son `ContextMenu`.

## 13. Interface avec l'hôte

Cette section décrit ce que le moteur échange avec l'hôte, sans imposer de forme d'API.

### 13.1 Chargement et dessin

- **Chargement** : à partir d'un fichier ou d'un texte source, avec un nom pour les diagnostics.
  Un texte source donné avec un répertoire de base est dans ce dossier, sinon à la racine de
  l'arborescence mémoire. Le chargement réussit ou échoue en bloc ; en cas d'échec, il signale
  ses diagnostics (§ 15) et ne remplace pas un arbre déjà chargé.
- **Imports** (§ 5.7) et fichiers image (§ 11.3) : avant le chargement, l'hôte peut donner une
  arborescence mémoire, des contenus par chemin relatif (layouts et images embarqués dans
  l'exécutable, par exemple), et des dossiers d'import sur disque, dans un ordre.
- **Mode strict** (facultatif) : l'hôte passe ses données au chargement, qui vérifie alors tous les
  noms et tous les champs lus dans le scope global, dans tout le programme : branches non prises,
  composants jamais instanciés, styles et arguments d'actions compris.
  - Les champs sont vérifiés à tous les niveaux (`$song.author.name`, `$track.name` dans
    `for $track in $tracks`), à travers les `for` imbriqués, les variables et les paramètres de
    composants, pour chaque instance.
  - Les données doivent avoir toutes les clés lues, même à `null`. À gauche d'un `??`, une clé est
    facultative.
  - Un champ est absent si **aucune** des valeurs possibles ne l'a : `$track.muted` est accepté si
    une piste au moins a `muted`. Un champ lu sur autre chose qu'un objet, un `for` sur autre chose
    qu'un tableau, sont des erreurs.
  - Sous un tableau vide, une valeur `null` ou une clé calculée, rien n'est vérifié. La longueur
    des tableaux ne l'est jamais.
  - Une variable déclarée dans une seule branche d'un `if`, et qui n'existe pas à l'extérieur, est
    une erreur quand elle est lue après ce `if`.
  - Les données du chargement ne sont pas gardées ; celles du dessin peuvent changer, et une valeur
    absente y reste un avertissement.
- **Dessin** : l'hôte demande de dessiner un node (identifiant donné, ou racine par défaut,
  § 7.5) dans un rectangle donné (la fenêtre pour l'écran entier), avec un document de données,
  une sortie et, pour une sortie interactive, l'état des entrées.
- **Échelle et font scale** : fournis par l'hôte à chaque dessin (§ 7.1).

### 13.2 Enregistrements

Avant le chargement, l'hôte charge les faces de police (avec leurs fichiers de police, pour la
mesure du texte) et enregistre la police par défaut et les icônes (§ 11.3) ; les widgets
(§ 13.5) et les actions (nom et types des paramètres). Les couleurs du moteur sont données à sa
création (§ 11.2). Ces enregistrements servent à la vérification du chargement. De même pour
les images que le layout nomme ; celles que nomment les données peuvent être chargées à tout moment
(§ 11.3).

### 13.3 Actions

```
on click: chord_picker_open($i);
on change: mixer_volume($i, $value);
```

- Une action est un nom simple (pas de `.` ni de `-`), suivi d'arguments entre parenthèses,
  obligatoires même vides.
- Les arguments sont évalués au moment de l'interaction, `$value` valant la valeur de l'événement,
  seul ou dans un calcul (`set(($value * 2))`, `open("{$value}.txt")`) ; l'événement transmis à
  l'hôte contient le nom de l'action, la liste des arguments (valeurs au modèle JSON) et le chemin
  du node source.
- Un argument est un booléen, un nombre sans unité ou une chaîne, pas un tableau ni un objet : on
  passe son index (`select($i)`) ou un de ses champs (`select($track.id)`). En mode strict, c'est
  une erreur au chargement quand les données le montrent.
- Au chargement, une action non enregistrée ou un nombre d'arguments différent est une erreur. À
  l'exécution, un argument du mauvais type produit un avertissement (une fois par action) et
  l'événement est ignoré.
- **Ordre** : les événements d'une frame sont transmis à l'hôte **après** le dessin de cette
  frame, dans l'ordre où ils se sont produits. L'arbre et les données ne changent pas pendant le
  parcours.

### 13.4 Scope global

- Le scope global est seulement lu : le fichier ne l'écrit jamais, le moteur non plus.
- `value: $name;` affiche la valeur ; un changement passe par une action
  (`on change: tempo_set($value);`). L'hôte modifie ses données et applique les effets de bord du
  changement ; la nouvelle valeur est affichée à la frame suivante.
- Un état dont seule l'interface a besoin est gardé par le moteur quand le type le prévoit (onglet
  d'un `Tabs`, éléments ouverts d'un `Tree`, sans `value`), sinon par l'hôte.
- Pendant une saisie ou un glissement, le moteur conserve l'état transitoire (texte en cours,
  curseur, position du curseur de défilement) associé au chemin du widget.

### 13.5 Widgets enregistrés

L'hôte peut enregistrer un type de widget : nom (majuscule), propriétés acceptées avec leur type,
événements, fonction de dessin et, facultativement, fonction de mesure.

La **fonction de mesure** (§ 7.6) reçoit les contraintes (largeur et hauteur maximales, peut-être
illimitées), les propriétés évaluées et la mesure du texte ; elle rend la taille souhaitée. Sans
fonction de mesure, une dimension `auto` vaut 0 : il faut alors fixer `width` / `height` ou
laisser le parent étirer le widget (`grow`, `align: stretch`).

La **fonction de dessin** reçoit le contexte **du node dessiné lui-même** : rectangle final
(la taille disponible pour se dessiner, déjà calculée par la mise en page), accès
à la sortie et à la mesure du texte (§ 14), état d'interaction (survol, clic ; toujours inactif
avec une sortie statique), propriétés évaluées, valeurs héritées (`font`, `color`, `zoom`),
données et variables visibles, et un moyen de déclencher les événements déclarés. Elle dessine
uniquement par les primitives du § 14.1, pour apparaître dans toutes les sorties.

## 14. Modèle de rendu

### 14.1 Primitives

Le moteur dessine tout par un petit jeu de primitives, que chaque sortie (`Painter`) implémente :

| Primitive | Paramètres |
|---|---|
| `rect` | rectangle, fill, stroke, rayons des coins |
| `circle` | centre, rayon, fill, stroke |
| `path` | commandes (déplacer, ligne, Bézier cubique, fermer), fill, stroke |
| `text` | point de la ligne de base, police (famille, taille), couleur, texte |
| `image` | image, rectangle d'un exemplaire, axes répétés, zone visible, rayons des coins de cette zone, opacité |
| `push_clip`, `pop_clip` | début et fin d'une zone de découpe rectangulaire (imbriquées) |
| `begin_node`, `end_node` | facultatif : début et fin d'un node (chemin, type, position dans le source) |

Le moteur calcule lui-même la taille et la place des images (`fit`, `background-size`,
`background-position`) : une sortie ne reçoit que le rectangle final d'un exemplaire, qui peut
dépasser la zone visible, et l'y coupe. Une couche est un seul appel, même répétée : chaque sortie
la répète avec ses propres moyens.

Coordonnées en pixels de sortie, échelle et `zoom` appliqués ; couleurs RVBA, l'opacité est dans
l'alpha.

### 14.2 Mesure du texte

Le moteur mesure le texte (largeur, hauteur de ligne, ligne de base) à partir des fichiers de
police enregistrés, indépendamment de la sortie. Il fait lui-même la troncature avec « … » et
l'alignement : une sortie ne reçoit que du texte déjà placé. Toutes les sorties partagent ainsi
les mêmes positions ; seul le lissage des glyphes peut différer.

Convention de mesure (celle d'ImGui), à partir des métriques de la police (ascendante `a`,
descendante `d` négative, en unités de la police) :

- la **taille** d'une police est sa **hauteur de ligne** : `a − d` vaut la taille en pixels
  (§ 7.1), sans interligne. Ce n'est pas la taille em de CSS : une sortie qui attend un em
  (SVG, HTML) convertit par `em = size × units per em / (a − d)` ;
- la **ligne de base** est à `top of the line + ⌈a × size / (a − d)⌉` ;
- la **largeur** d'un texte est la somme des avances, sans crénage ni ligature, arrondie au pixel
  supérieur ;
- chaque face d'une famille a ses propres métriques : un texte gras ou italique est mesuré avec le
  fichier de sa face (§ 9.17) ;
- un caractère absent de la face est pris dans les polices de repli de sa famille (§ 11.3) ;
- un `Label` a une ligne par `\n` ; plus haut que ses lignes, il les centre verticalement. Avec
  `markup`, les polices d'une ligne partagent sa ligne de base (§ 9.28).

### 14.3 Sorties interactives et statiques

- Une sortie **interactive** fournit en plus les entrées (pointeur, boutons, molette, clavier,
  focus) et produit des événements.
- Une sortie **statique** dessine un état figé : pas de survol ni d'appui, listes fermées, zones
  défilantes à leur position courante, `TextEdit` sans curseur, pas d'infobulle, pas de menu
  contextuel. Une option peut forcer un état (survol d'un chemin donné) pour documenter un écran.

### 14.4 Widgets natifs d'une bibliothèque

Tous les types builtin se dessinent par les primitives. Une implémentation peut, dans une sortie
interactive, confier un widget à la bibliothèque graphique de la plateforme lorsque refaire son
interaction serait trop coûteux (typiquement l'édition de texte). Elle doit alors garder pour les
autres sorties un dessin par les primitives, au plus près de l'aspect natif. Un léger écart
d'aspect est accepté pour ces seuls widgets.

## 15. Diagnostics

| Catégorie | Moment | Effet |
|---|---|---|
| syntaxe | chargement | échec du chargement |
| vérification | chargement | échec du chargement |
| exécution | dessin | avertissement, une fois par cause |

- **Vérification** : type, propriété, symbole, style, composant ou action inconnus ; variable ou
  champ absent des données en mode strict (§ 13.1) ; valeur du mauvais type ; nombre d'arguments
  d'une action ; identifiants en double ; `NodeRef` incorrect ; `Tooltip` écrit comme node ;
  dépendance circulaire entre variables ou entre styles ; longueur sans
  unité, unité refusée par la propriété, unités incompatibles dans un calcul, quand les unités sont
  connues au chargement (§ 7.1) ; fichier image introuvable ou incorrect (§ 11.3).
- **Exécution** : variable introuvable, champ ou index absent, index qui n'est pas un nombre entier,
  argument ou opérande du mauvais type, couleur incorrecte, division par zéro, type, mot-clé ou
  unité incorrects d'une valeur venue du scope global, `value` d'un `Combo` hors de ses `items`,
  style nommé par une variable inconnu, en boucle ou non applicable (§ 5.3), nom d'image ou d'icône
  lu dans les données et non chargé (§ 11.3), balise d'un `markup` inconnue ou mal fermée, propriété
  d'une balise fausse ou sans effet (§ 9.28).

Un diagnostic doit indiquer le fichier, la ligne et la colonne (comptées à partir de 1, colonnes
en points de code), et un message : `main.layout:42:17: ';' expected`. Le moteur doit rapporter
toutes les erreurs de vérification qu'il trouve, pas seulement la première. Il peut s'arrêter à la
première erreur de syntaxe d'un fichier : ce fichier n'est alors pas vérifié, et le chargement
échoue.

Le moteur donne chaque diagnostic à l'hôte, qui choisit où l'écrire ; sans choix, il est écrit sur
la sortie standard. Un diagnostic d'exécution est donné à nouveau après un nouveau chargement.

## 16. Décisions et questions ouvertes

Décidé :

- Arithmétique de base (`+ - * /`) et expression conditionnelle (`cond ? a : b`) entre parenthèses,
  comparaisons, `&&`, `||`, `??` ; pas de fonctions, sauf `lighten`, `darken`, `mix` et
  `contrast`, qui calculent une couleur, et l'écriture `image("path")`, qui nomme un fichier.
- Actions en syntaxe d'appel de fonction C (`chord_picker_open(…)`), sans notation pointée.
- `#` pour l'identifiant d'un node et pour les couleurs, distingués par leur place.
- Événements de composant : paramètre `event change`, déclenché par `trigger change(…)`.
- Ordre libre au niveau fichier ; node découpé par `NodeRef` (`Row #brand;`), type vérifié.
- Styles nommés sans type ; `style Type { … }` pour le type style.
- Une seule notation `$` ; scopes emboîtés (handler, bloc, composant, layout, global),
  lecture du plus intérieur au global ; déclaration toujours locale ; le scope global n'est
  jamais écrit par le fichier.
- Pas de `bind` : toute interaction passe par une action de l'hôte, qui applique ses effets de
  bord.
- Bloc lu de haut en bas, variable redéclarable ; un node et une itération ont un scope, un `if`
  n'en a pas. Pas de mot-clé pour écrire dans un scope extérieur.
- Mode strict : données passées au chargement, plutôt qu'une liste de noms déclarés par l'hôte.
- Réglages d'apparence modifiables à l'exécution : `$x = $x ?? default;`.
- Couleurs `#rrggbb`, `#rrggbbaa`, `rgb(r, g, b)`, `rgb(r, g, b, a)` (opacité de 0 à 1) ;
  `lighten(c, n%)` et `darken(c, n%)` en OKLCH, `mix(c1, c2, n%)` en RVB, `contrast(c)` blanc ou
  noir.
- Rendu par primitives, identique dans toutes les sorties.
- Extension `.layout`.
- `style` définit un style, `use` l'applique, dans un node ou un autre style. `use` ne sert que pour
  les styles : un composant s'écrit comme un type builtin.
- Un bloc s'applique de haut en bas ; un shorthand vaut les propriétés qu'il couvre.
- Bordure dessinée à l'intérieur, sur le padding, sans prendre de place (§ 7.2), comme ImGui.
- Taille de police = hauteur de ligne, arrondie au pixel ; font scale de l'hôte (§ 7.1,
  § 14.2).
- Gras et italique : faces d'une famille (`font-weight: regular | bold`, `font-style: normal |
  italic`), chargées une à une par l'hôte ; une face absente est remplacée par la regular, sans
  gras synthétique. Shorthand `font: [family] [weight] [style] [size]`, dans cet ordre : un poids et
  un style non écrits reviennent à leur valeur initiale, comme en CSS ; une famille et une taille
  non écrites gardent leur valeur (§ 9.17, § 11.3).
- Fallback de chaque propriété de chaque type, écrit explicitement : une valeur, `inherited` ou
  `default`, la valeur de la racine virtuelle (§ 10). Aucune valeur implicite.
- Racine virtuelle : `color` `foreground`, `font-name` et `font-size` de la police par défaut,
  hérités par la racine qui ne les écrit pas (§ 10, § 11.3).
- Contrôles (`Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`) : `color`, `font-name` et
  `font-size` de la racine virtuelle (`default`), et non du parent, comme en CSS ; `text-align`
  reste hérité (§ 9.8, § 9.17, § 10).
- `TextEdit` : padding `3px 5px`, sur une ligne comme sur plusieurs, autour d'un contenu de 16 px
  de haut ; sur une ligne, la ligne y est centrée (§ 8.22, § 10).
- Six couleurs du moteur, seuls noms de couleurs, données à la création du moteur et fixes
  ensuite ; l'apparence d'un type se change par un type style (§ 11.2).
- Longueurs toujours typées, sans unité par défaut : `px` logique, `dpx` pixel de sortie, `%`,
  `em` pour les polices (§ 7.1) ; seul le littéral `0` s'en passe ; calculs sans conversion
  entre unités (§ 6.2).
- `Overlay` modal et centré, ouvert par un booléen des données ; le moteur émet `close` et ne le
  ferme pas lui-même (§ 7.7).
- `Dialog` non modal, toujours déplaçable par sa barre de titre, ouvert de la même façon ; un modal
  est un `Dialog` dans un `Overlay` (§ 7.8).
- Blocs d'état `:hover` et `:pressed` : l'état gagne sur les autres propriétés, toutes y sont
  permises (§ 5.11). Le hover remonte tout l'arbre, un clic s'arrête au node qui le consomme
  (§ 12.3).
- `enabled` (§ 9.12) : hérité par le contenu ; état `:disabled`, sinon demi-opacité ; le clic ne
  va nulle part ; infobulle, défilement et sélection d'un `TextEdit` gardés.
- `Slider` : bornes `0` et `100`, `step: 1;`, `max - min` multiple de `step` ; valeur
  `min + k × step`, montrée avec les décimales de `step` ou de `min` (§ 9.29, § 9.42).
- Cadre de `Combo`, `Slider` et `TextEdit` : leur `border` (`1dpx border`) et leur `rounding`,
  `primary` avec le focus pour un `TextEdit` ; celui d'un `Toggle` est de `1dpx` ; le trait sous la
  barre de titre d'un `Dialog` a la couleur et l'épaisseur de son `border-top` (§ 8, § 9.4).
- Infobulle : propriété `tooltip`, un texte, avec ses balises si le node a `markup`, sur tous les
  nodes sauf `Overlay` et `Dialog` ; apparence donnée par le type style `Tooltip` ; montrée après
  500 ms sans bouger, fixe, devant tout (§ 8.24, § 9.50). Un node `Tooltip { … }` au contenu riche
  pourra venir plus tard.
- Pas de retour à la ligne automatique dans un `Label` ou un `TextEdit` : une ligne ne finit qu'à
  un `\n`.
- Plusieurs apparences dans un texte : des balises dans la chaîne, pour qu'elle puisse venir entière
  des données, et non des nodes enfants. Une balise nomme un style : les données disent ce qui est
  mis en valeur, le layout comment. `<style …>` écrit les propriétés dans le texte, pour ce que le
  layout ne prévoit pas. Lues seulement avec `markup: true;`, par tous les types qui ont un `text`,
  et dans les `items` d'un `Combo`. Un cadre (fond, bordure) sur un morceau, qu'un `Row` ne peut pas entourer, mais toujours aucun sur
  le `Label` (§ 9.28, § 9.46).
- `ContextMenu`, ouvert par un clic sur son parent, droit par défaut, gauche avec `open-on: click`
  (un bouton « ⋮ »), après le `click` ou le `right-click` du parent s'il en a un ; au pointeur après
  un clic droit, sous le parent sinon ; état ouvert gardé par le moteur sans `open`, par l'hôte
  avec, signalé par `change` ; éléments `MenuItem`, sous-menus `Menu`, `Separator` ; contenu évalué
  à l'ouverture, figé jusqu'à la fermeture ; devant tout (§ 7.9).
- `Tabs` de nodes `Tab`, un titre et une page chacun ; onglet choisi gardé par le moteur sans
  `value`, par l'hôte avec, signalé par `change` ; taille `auto` de la plus grande page ; état
  `:checked` du `Tab` choisi, sinon une marque `primary` (§ 8.20, § 8.21).
- `Tree` de nodes `TreeItem`, une ligne chacun (flèche, icône, texte, puis enfants de la ligne) et
  ses sous-éléments sous lui ; état ouvert gardé par le moteur sans `open`, par l'hôte avec, signalé
  par `change` ; sélection écrite par l'hôte avec `selected`, état `:checked`, sinon un fond
  `primary` (§ 8.25, § 8.26).
- Composant récursif : seulement dans le contenu de sa racine, arrêté par les données, au plus 100
  instances imbriquées (§ 5.4).
- Pas de type tableau : un tableau s'écrit avec un `Grid` (§ 8.6).
- Pas de clé pour les itérations de `for` : l'état gardé suit l'index, et l'hôte ne décale pas une
  liste pendant que l'utilisateur interagit avec elle (§ 5.6). À revoir avec un cas réel.
- `:checked` aussi pour un `Toggle` (sa `value`) et un `MenuItem` (son `checked`, qui dessine une
  coche à la place de l'icône, § 9.7) ; `:focus` pour un `TextEdit` en cours d'édition, appliqué
  après `:checked` et avant `:hover`, exclu par `:disabled` ; un bloc `:focus` qui écrit la bordure
  remplace le cadre `primary` (§ 5.11). Les autres contrôles auront `:focus` avec le clavier.
- Images : `image("path")` est toujours un fichier, cherché comme un import et vérifié au
  chargement ; toute autre valeur est un nom chargé par l'hôte. Pas de distinction par les
  guillemets ou par l'extension, pas de recherche de l'un à l'autre (§ 9.22, § 11.3).
- Fond : noms, valeurs et valeurs initiales de CSS, avec `background` comme shorthand des propriétés
  `background-*`, et non comme synonyme de `background-color` : ce qu'il n'écrit pas est remis à sa
  valeur initiale. Dans `background`, un nom est toujours une couleur ; une image de l'hôte se nomme
  dans `background-image` (§ 9.3).

Ouvert, de la plus haute priorité à la plus basse :

1. Erreurs au dessin : chaque valeur fausse ou absente donne un avertissement, écrit sur la sortie
   standard ou là où l'hôte le choisit (§ 15) ; trouver un signalement visible dans la fenêtre.
2. Widgets enregistrés (§ 13.5) : API provisoire, dans un en-tête interne
   (`sle/internal/widget_type.hpp`).
3. Raccourcis clavier déclarés dans le fichier (`on key "Space": transport_play();`).
4. Texte : annulation dans un `TextEdit`.
5. Clavier : Tab d'un contrôle au suivant, contrôles autres que `TextEdit` utilisables au clavier ;
   flèches, Entrée, gauche et droite dans un menu contextuel (§ 7.9) ; flèches dans la barre d'un
   `Tabs` et dans un `Tree` ; `:focus` de ces contrôles.
6. Rechargement à chaud (relire un fichier modifié en gardant l'arbre précédent en cas d'erreur).
7. `Dialog` : taille changée par l'utilisateur, place gardée d'une exécution à l'autre.
8. Plusieurs racines dans une frame avec une sortie interactive (§ 7.5) : l'état d'interaction est
    partagé, et les appuis n'atteignent que la première racine dessinée.
9. État forcé d'une sortie statique, comme le survol d'un chemin (§ 14.3) : spécifié, pas
    implémenté. Aussi un menu contextuel ouvert, pour illustrer les § 8.4, § 8.10 et § 8.11.
10. Infobulle au contenu riche : un node `Tooltip { … }` écrit dans le node, ou un composant
    (icône, image, plusieurs colonnes), à la place du texte de `tooltip` (§ 8.24).
11. Poids de police autres que `regular` et `bold` (`300`…`900`, comme en CSS), gras ou
    italique synthétique pour une face absente.
12. `Tabs` : barre plus étroite que ses onglets (défilement, menu des onglets cachés), barre sur un
    autre côté, onglets fermés ou déplacés par l'utilisateur.
13. `Tree` : les sous-éléments d'un élément fermé sont construits à chaque frame (coût d'un très
    grand arbre) ; éléments déplacés par l'utilisateur (glisser-déposer), renommés sur place ;
    traits entre les niveaux.
14. Hôte avec sa propre boucle (`Engine::frame()` sur tout l'affichage) : le moteur ne dit pas si
    le pointeur est sur l'un de ses nodes, donc un clic sur un `Button` atteint aussi l'hôte ; et
    le rectangle d'un node ne se trouve que par son chemin dans `Engine::boxes()`, pas par son id.
15. Images : autres formats (JPEG, SVG), image découpée en neuf parties dont les coins gardent leur
    taille, opacité d'une image de fond ou couleur comme couche (voile sur une photo), place de
    l'image dans une `Image` avec `cover`, image dans un `Button`, un `MenuItem` ou un `TreeItem` à
    la place de son icône.
16. `markup` (§ 9.28) : plus tard, balises dans `shortcut`, morceau qui reçoit un clic (lien), image
    dans le texte (icône parmi les mots).
