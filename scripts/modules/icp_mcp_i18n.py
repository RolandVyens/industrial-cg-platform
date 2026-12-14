# SPDX-FileCopyrightText: 2026 Industrial CG Platform Contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""MCP localization using the same Blender registration seam as ViewLayer Manager."""
import re
import string
import bpy

__all__ = ('register_translations', 'unregister_translations', 'pgettext_iface', 'pgettext_tip', 'pgettext_rpt', 'translate_message', 'get_translation_dictionary', 'CONTEXT')
_DOMAIN = 'industrial_cg_platform_mcp_ui'
CONTEXT = 'ICP_MCP'
_REGISTERED = False
_MESSAGES = {'MCP': ('MCP', 'MCP', 'MCP'),
 'The MCP bridge address is unavailable. Another server may be using this port. Stop it or choose another port.': (
     'MCP \u6865\u63a5\u5730\u5740\u4e0d\u53ef\u7528\uff0c\u7aef\u53e3\u53ef\u80fd\u5df2\u88ab\u5176\u4ed6\u670d\u52a1\u5360\u7528\u3002\u8bf7\u505c\u6b62\u8be5\u670d\u52a1\u6216\u9009\u62e9\u5176\u4ed6\u7aef\u53e3\u3002',
     'MCP \u6a4b\u63a5\u4f4d\u5740\u7121\u6cd5\u4f7f\u7528\uff0c\u9023\u63a5\u57e0\u53ef\u80fd\u5df2\u88ab\u5176\u4ed6\u670d\u52d9\u4f54\u7528\u3002\u8acb\u505c\u6b62\u8a72\u670d\u52d9\u6216\u9078\u64c7\u5176\u4ed6\u9023\u63a5\u57e0\u3002',
     'L\u2019adresse de la passerelle MCP est indisponible. Un autre serveur utilise peut-\u00eatre ce port. Arr\u00eatez-le ou choisissez un autre port.'),
 'The MCP connection check timed out. Check that the bridge address is available and belongs to this Blender.': (
     'MCP \u8fde\u63a5\u68c0\u67e5\u8d85\u65f6\u3002\u8bf7\u68c0\u67e5\u6865\u63a5\u5730\u5740\u662f\u5426\u53ef\u7528\uff0c\u5e76\u786e\u8ba4\u8fde\u63a5\u7684\u662f\u5f53\u524d Blender\u3002',
     'MCP \u9023\u7dda\u6aa2\u67e5\u903e\u6642\u3002\u8acb\u6aa2\u67e5\u6a4b\u63a5\u4f4d\u5740\u662f\u5426\u53ef\u7528\uff0c\u4e26\u78ba\u8a8d\u9023\u7dda\u81f3\u76ee\u524d\u7684 Blender\u3002',
     'La v\u00e9rification de connexion MCP a expir\u00e9. V\u00e9rifiez que l\u2019adresse de la passerelle est disponible et correspond \u00e0 cette instance de Blender.'),
 'Host': ('\u4e3b\u673a', '\u4e3b\u6a5f', 'H\u00f4te'),
 'Port': ('\u7aef\u53e3', '\u9023\u63a5\u57e0', 'Port'),
 'Start': ('\u542f\u52a8', '\u555f\u52d5', 'D\u00e9marrer'),
 'Stop': ('\u505c\u6b62', '\u505c\u6b62', 'Arr\u00eater'),
 'Advanced': ('\u9ad8\u7ea7', '\u9032\u968e', 'Avanc\u00e9'),
 'Auto Start': ('\u81ea\u52a8\u542f\u52a8', '\u81ea\u52d5\u555f\u52d5', 'D\u00e9marrage automatique'),
 'Auto Start Delay': ('\u81ea\u52a8\u542f\u52a8\u5ef6\u8fdf', '\u81ea\u52d5\u555f\u52d5\u5ef6\u9072', 'D\u00e9lai de d\u00e9marrage automatique'),
 'Timer Interval': ('\u6d3b\u52a8\u8f6e\u8be2\u95f4\u9694', '\u6d3b\u52d5\u8f2a\u8a62\u9593\u9694', 'Intervalle de scrutation actif'),
 'Timer Interval Idle': ('\u7a7a\u95f2\u8f6e\u8be2\u95f4\u9694', '\u9592\u7f6e\u8f2a\u8a62\u9593\u9694', 'Intervalle de scrutation au repos'),
 'Idle Delay': ('\u8fdb\u5165\u7a7a\u95f2\u7684\u5ef6\u8fdf', '\u9032\u5165\u9592\u7f6e\u7684\u5ef6\u9072', 'D\u00e9lai de mise au repos'),
 'Log': ('\u65e5\u5fd7', '\u65e5\u8a8c', 'Journal'),
 'AI Clients': ('AI \u5ba2\u6237\u7aef', 'AI \u7528\u6236\u7aef', 'Clients IA'),
 'Configuration only': ('\u4ec5\u8868\u793a\u914d\u7f6e\u72b6\u6001', '\u50c5\u8868\u793a\u8a2d\u5b9a\u72c0\u614b', '\u00c9tat de configuration uniquement'),
 'Add': ('\u6dfb\u52a0', '\u65b0\u589e', 'Ajouter'),
 'Update': ('\u66f4\u65b0', '\u66f4\u65b0', 'Mettre \u00e0 jour'),
 'Copy Config': ('\u590d\u5236\u914d\u7f6e', '\u8907\u88fd\u8a2d\u5b9a', 'Copier la configuration'),
 'Check Connection': ('\u68c0\u67e5\u8fde\u63a5', '\u6aa2\u67e5\u9023\u7dda', 'V\u00e9rifier la connexion'),
 'Help': ('\u5e2e\u52a9', '\u8aaa\u660e', 'Aide'),
 'Close': ('\u5173\u95ed', '\u95dc\u9589', 'Fermer'),
 'Yes': ('\u662f', '\u662f', 'Oui'),
 'Cancel': ('\u53d6\u6d88', '\u53d6\u6d88', 'Annuler'),
 'Not checked': ('\u5c1a\u672a\u68c0\u67e5', '\u5c1a\u672a\u6aa2\u67e5', 'Non v\u00e9rifi\u00e9'),
 'Not configured': ('\u5c1a\u672a\u914d\u7f6e', '\u5c1a\u672a\u8a2d\u5b9a', 'Non configur\u00e9'),
 'Configured \u00b7 Reload client': ('\u5df2\u914d\u7f6e \u00b7 \u8bf7\u91cd\u8f7d\u5ba2\u6237\u7aef', '\u5df2\u8a2d\u5b9a \u00b7 \u8acb\u91cd\u65b0\u8f09\u5165\u7528\u6236\u7aef', 'Configur\u00e9 \u00b7 Recharger le client'),
 'Update required': ('\u9700\u8981\u66f4\u65b0', '\u9700\u8981\u66f4\u65b0', 'Mise \u00e0 jour n\u00e9cessaire'),
 'Read error': ('\u8bfb\u53d6\u5931\u8d25', '\u8b80\u53d6\u5931\u6557', 'Erreur de lecture'),
 'Unknown': ('\u672a\u77e5', '\u672a\u77e5', 'Inconnu'),
 'Bridge stopped': ('\u6865\u63a5\u5df2\u505c\u6b62', '\u6a4b\u63a5\u5df2\u505c\u6b62', 'Passerelle arr\u00eat\u00e9e'),
 'Bridge listening': ('\u6865\u63a5\u6b63\u5728\u76d1\u542c', '\u6a4b\u63a5\u6b63\u5728\u76e3\u807d', 'Passerelle \u00e0 l\u2019\u00e9coute'),
 'Listening on {host}:{port}': ('\u6b63\u5728\u76d1\u542c {host}:{port}', '\u6b63\u5728\u76e3\u807d {host}:{port}', '\u00c0 l\u2019\u00e9coute sur {host}:{port}'),
 'Configure': ('\u914d\u7f6e', '\u8a2d\u5b9a', 'Configurer'),
 'Configure...': ('\u914d\u7f6e\u2026', '\u8a2d\u5b9a\u2026', 'Configurer\u2026'),
 'Start Bridge': ('\u542f\u52a8\u6865\u63a5', '\u555f\u52d5\u6a4b\u63a5', 'D\u00e9marrer la passerelle'),
 'Stop Bridge': ('\u505c\u6b62\u6865\u63a5', '\u505c\u6b62\u6a4b\u63a5', 'Arr\u00eater la passerelle'),
 'Add to AI': ('\u6dfb\u52a0\u5230 AI', '\u65b0\u589e\u81f3 AI', 'Ajouter \u00e0 un client IA'),
 'Copy Configuration': ('\u590d\u5236\u914d\u7f6e', '\u8907\u88fd\u8a2d\u5b9a', 'Copier la configuration'),
 'MCP Help': ('MCP \u5e2e\u52a9', 'MCP \u8aaa\u660e', 'Aide MCP'),
 'Configure ICP MCP or connect it to an AI client': ('\u914d\u7f6e ICP MCP \u6216\u5c06\u5176\u8fde\u63a5\u5230 AI \u5ba2\u6237\u7aef',
                                                     '\u8a2d\u5b9a ICP MCP \u6216\u5c07\u5176\u9023\u63a5\u81f3 AI \u7528\u6236\u7aef',
                                                     'Configurer ICP MCP ou le connecter \u00e0 un client IA'),
 'Start MCP Bridge Server': ('\u542f\u52a8 MCP \u6865\u63a5\u670d\u52a1', '\u555f\u52d5 MCP \u6a4b\u63a5\u670d\u52d9', 'D\u00e9marrer la passerelle MCP'),
 'Stop MCP Server': ('\u505c\u6b62 MCP \u670d\u52a1', '\u505c\u6b62 MCP \u670d\u52d9', 'Arr\u00eater le serveur MCP'),
 'Stop the MCP Bridge Server': ('\u505c\u6b62 MCP \u6865\u63a5\u670d\u52a1', '\u505c\u6b62 MCP \u6a4b\u63a5\u670d\u52d9', 'Arr\u00eater la passerelle MCP'),
 'Start the MCP socket bridge server that the MCP server can connect to': ('\u542f\u52a8\u4f9b MCP Server \u8fde\u63a5\u7684\u5957\u63a5\u5b57\u6865\u63a5\u670d\u52a1',
                                                                           '\u555f\u52d5\u4f9b MCP Server \u9023\u63a5\u7684\u901a\u8a0a\u7aef\u6a4b\u63a5\u670d\u52d9',
                                                                           'D\u00e9marrer la passerelle socket \u00e0 '
                                                                           'laquelle le serveur MCP peut se '
                                                                           'connecter'),
 'Server is running': ('\u670d\u52a1\u6b63\u5728\u8fd0\u884c', '\u670d\u52d9\u6b63\u5728\u57f7\u884c', 'Le serveur est en cours d\u2019ex\u00e9cution'),
 'Server is stopped': ('\u670d\u52a1\u5df2\u505c\u6b62', '\u670d\u52d9\u5df2\u505c\u6b62', 'Le serveur est arr\u00eat\u00e9'),
 'Online access must be enabled in the system preferences': ('\u9700\u8981\u5728\u7cfb\u7edf\u504f\u597d\u8bbe\u7f6e\u4e2d\u5141\u8bb8\u5728\u7ebf\u8bbf\u95ee',
                                                             '\u9700\u8981\u5728\u7cfb\u7d71\u504f\u597d\u8a2d\u5b9a\u4e2d\u5141\u8a31\u7dda\u4e0a\u5b58\u53d6',
                                                             'Autorisez l\u2019acc\u00e8s en ligne dans les '
                                                             'pr\u00e9f\u00e9rences syst\u00e8me'),
 'Use `--command blender_mcp` to start the MCP bridge server in background mode': ('\u540e\u53f0\u6a21\u5f0f\u8bf7\u4f7f\u7528 --command '
                                                                                   'blender_mcp \u542f\u52a8 MCP \u6865\u63a5',
                                                                                   '\u80cc\u666f\u6a21\u5f0f\u8acb\u4f7f\u7528 --command '
                                                                                   'blender_mcp \u555f\u52d5 MCP \u6a4b\u63a5',
                                                                                   'Utilisez --command '
                                                                                   'blender_mcp pour '
                                                                                   'd\u00e9marrer la passerelle '
                                                                                   'MCP en arri\u00e8re-plan'),
 'MCP server started on {:s}:{:d}': ('MCP \u670d\u52a1\u5df2\u542f\u52a8\u4e8e {:s}:{:d}',
                                     'MCP \u670d\u52d9\u5df2\u555f\u52d5\u65bc {:s}:{:d}',
                                     'Serveur MCP d\u00e9marr\u00e9 sur {:s}:{:d}'),
 'MCP bridge server stopped': ('MCP \u6865\u63a5\u670d\u52a1\u5df2\u505c\u6b62', 'MCP \u6a4b\u63a5\u670d\u52d9\u5df2\u505c\u6b62', 'Passerelle MCP arr\u00eat\u00e9e'),
 'Stop the bridge and finish any current operation to edit.': ('\u8bf7\u5148\u505c\u6b62\u6865\u63a5\u5e76\u7b49\u5f85\u5f53\u524d\u64cd\u4f5c\u5b8c\u6210\uff0c\u518d\u4fee\u6539\u3002',
                                                               '\u8acb\u5148\u505c\u6b62\u6a4b\u63a5\u4e26\u7b49\u5f85\u76ee\u524d\u64cd\u4f5c\u5b8c\u6210\uff0c\u518d\u4fee\u6539\u3002',
                                                               'Arr\u00eatez la passerelle et terminez '
                                                               'l\u2019op\u00e9ration en cours avant de modifier.'),
 'Stop the bridge before changing its address': ('\u4fee\u6539\u5730\u5740\u524d\u8bf7\u5148\u505c\u6b62\u6865\u63a5',
                                                 '\u4fee\u6539\u4f4d\u5740\u524d\u8acb\u5148\u505c\u6b62\u6a4b\u63a5',
                                                 'Arr\u00eatez la passerelle avant de modifier son adresse'),
 'Host must not be empty': ('\u4e3b\u673a\u4e0d\u80fd\u4e3a\u7a7a', '\u4e3b\u6a5f\u4e0d\u53ef\u70ba\u7a7a', 'L\u2019h\u00f4te ne doit pas \u00eatre vide'),
 'Unknown MCP preference': ('\u672a\u77e5\u7684 MCP \u8bbe\u7f6e', '\u672a\u77e5\u7684 MCP \u8a2d\u5b9a', 'Pr\u00e9f\u00e9rence MCP inconnue'),
 'Could not start the MCP bridge; check Online Access and the port': ('\u65e0\u6cd5\u542f\u52a8 MCP \u6865\u63a5\uff0c\u8bf7\u68c0\u67e5\u5728\u7ebf\u8bbf\u95ee\u6743\u9650\u548c\u7aef\u53e3',
                                                                      '\u7121\u6cd5\u555f\u52d5 MCP \u6a4b\u63a5\uff0c\u8acb\u6aa2\u67e5\u7dda\u4e0a\u5b58\u53d6\u6b0a\u9650\u548c\u9023\u63a5\u57e0',
                                                                      'Impossible de d\u00e9marrer la passerelle '
                                                                      'MCP ; v\u00e9rifiez l\u2019acc\u00e8s en ligne et le '
                                                                      'port'),
 'Could not stop the MCP bridge': ('\u65e0\u6cd5\u505c\u6b62 MCP \u6865\u63a5', '\u7121\u6cd5\u505c\u6b62 MCP \u6a4b\u63a5', 'Impossible d\u2019arr\u00eater la passerelle MCP'),
 'The bundled MCP Server is missing. Use the complete ICP release ZIP.': ('\u7f3a\u5c11\u5185\u7f6e MCP Server\uff0c\u8bf7\u4f7f\u7528\u5b8c\u6574 ICP \u53d1\u5e03 ZIP\u3002',
                                                                          '\u7f3a\u5c11\u5167\u5efa MCP Server\uff0c\u8acb\u4f7f\u7528\u5b8c\u6574 ICP \u767c\u884c ZIP\u3002',
                                                                          'Le serveur MCP int\u00e9gr\u00e9 est '
                                                                          'absent. Utilisez l\u2019archive ZIP '
                                                                          'ICP compl\u00e8te.'),
 'The bundled MCP Python or launcher is missing': ('\u7f3a\u5c11\u5185\u7f6e MCP Python \u6216\u542f\u52a8\u5668',
                                                   '\u7f3a\u5c11\u5167\u5efa MCP Python \u6216\u555f\u52d5\u5668',
                                                   'Le Python MCP int\u00e9gr\u00e9 ou son lanceur est absent'),
 'Bundled MCP server unavailable. Check your installation.': ('\u5185\u7f6e MCP Server \u4e0d\u53ef\u7528\uff0c\u8bf7\u68c0\u67e5\u5b89\u88c5\u662f\u5426\u5b8c\u6574\u3002',
                                                              '\u5167\u5efa MCP Server \u7121\u6cd5\u4f7f\u7528\uff0c\u8acb\u6aa2\u67e5\u5b89\u88dd\u662f\u5426\u5b8c\u6574\u3002',
                                                              'Serveur MCP int\u00e9gr\u00e9 indisponible. V\u00e9rifiez '
                                                              'votre installation.'),
 'The bundled MCP extension could not be enabled': ('\u65e0\u6cd5\u542f\u7528\u5185\u7f6e MCP \u6269\u5c55',
                                                    '\u7121\u6cd5\u555f\u7528\u5167\u5efa MCP \u64f4\u5145\u5957\u4ef6',
                                                    'Impossible d\u2019activer l\u2019extension MCP int\u00e9gr\u00e9e'),
 'The MCP configuration window requires the Blender GUI': ('MCP \u914d\u7f6e\u7a97\u53e3\u9700\u8981 Blender \u56fe\u5f62\u754c\u9762',
                                                           'MCP \u8a2d\u5b9a\u8996\u7a97\u9700\u8981 Blender \u5716\u5f62\u4ecb\u9762',
                                                           'La fen\u00eatre de configuration MCP n\u00e9cessite '
                                                           'l\u2019interface graphique de Blender'),
 'Start the bridge, add or update your AI client, then review its trust prompts and reload it. Copy Config allows manual setup. Check Connection tests the bundled server and Blender only.': ('\u5148\u542f\u52a8\u6865\u63a5\uff0c\u6dfb\u52a0\u6216\u66f4\u65b0 '
                                                                                                                                                                                               'AI '
                                                                                                                                                                                               '\u5ba2\u6237\u7aef\uff0c\u518d\u786e\u8ba4\u5ba2\u6237\u7aef\u7684\u4fe1\u4efb\u63d0\u793a\u5e76\u91cd\u8f7d\u3002\u53ef\u7528\u201c\u590d\u5236\u914d\u7f6e\u201d\u624b\u52a8\u8bbe\u7f6e\u3002\u201c\u68c0\u67e5\u8fde\u63a5\u201d\u4ec5\u68c0\u67e5\u5185\u7f6e '
                                                                                                                                                                                               'Server '
                                                                                                                                                                                               '\u548c '
                                                                                                                                                                                               'Blender\u3002',
                                                                                                                                                                                               '\u5148\u555f\u52d5\u6a4b\u63a5\uff0c\u65b0\u589e\u6216\u66f4\u65b0 '
                                                                                                                                                                                               'AI '
                                                                                                                                                                                               '\u7528\u6236\u7aef\uff0c\u518d\u78ba\u8a8d\u7528\u6236\u7aef\u7684\u4fe1\u4efb\u63d0\u793a\u4e26\u91cd\u65b0\u8f09\u5165\u3002\u53ef\u7528\u300c\u8907\u88fd\u8a2d\u5b9a\u300d\u624b\u52d5\u8a2d\u5b9a\u3002\u300c\u6aa2\u67e5\u9023\u7dda\u300d\u50c5\u6aa2\u67e5\u5167\u5efa '
                                                                                                                                                                                               'Server '
                                                                                                                                                                                               '\u548c '
                                                                                                                                                                                               'Blender\u3002',
                                                                                                                                                                                               'D\u00e9marrez '
                                                                                                                                                                                               'la '
                                                                                                                                                                                               'passerelle, '
                                                                                                                                                                                               'ajoutez '
                                                                                                                                                                                               'ou '
                                                                                                                                                                                               'mettez '
                                                                                                                                                                                               '\u00e0 '
                                                                                                                                                                                               'jour '
                                                                                                                                                                                               'votre '
                                                                                                                                                                                               'client '
                                                                                                                                                                                               'IA, '
                                                                                                                                                                                               'validez '
                                                                                                                                                                                               'ses '
                                                                                                                                                                                               'demandes '
                                                                                                                                                                                               'de '
                                                                                                                                                                                               'confiance '
                                                                                                                                                                                               'puis '
                                                                                                                                                                                               'rechargez-le. '
                                                                                                                                                                                               'Copier '
                                                                                                                                                                                               'la '
                                                                                                                                                                                               'configuration '
                                                                                                                                                                                               'permet '
                                                                                                                                                                                               'une '
                                                                                                                                                                                               'installation '
                                                                                                                                                                                               'manuelle. '
                                                                                                                                                                                               'V\u00e9rifier '
                                                                                                                                                                                               'la '
                                                                                                                                                                                               'connexion '
                                                                                                                                                                                               'teste '
                                                                                                                                                                                               'uniquement '
                                                                                                                                                                                               'le '
                                                                                                                                                                                               'serveur '
                                                                                                                                                                                               'int\u00e9gr\u00e9 '
                                                                                                                                                                                               'et '
                                                                                                                                                                                               'Blender.'),
 'Finish the current operation before starting another.': ('\u8bf7\u7b49\u5f85\u5f53\u524d\u64cd\u4f5c\u5b8c\u6210\u540e\u518d\u5f00\u59cb\u5176\u4ed6\u64cd\u4f5c\u3002',
                                                           '\u8acb\u7b49\u5f85\u76ee\u524d\u64cd\u4f5c\u5b8c\u6210\u5f8c\u518d\u958b\u59cb\u5176\u4ed6\u64cd\u4f5c\u3002',
                                                           'Terminez l\u2019op\u00e9ration en cours avant d\u2019en '
                                                           'd\u00e9marrer une autre.'),
 'Reading client configuration\u2026': ('\u6b63\u5728\u8bfb\u53d6\u5ba2\u6237\u7aef\u914d\u7f6e\u2026', '\u6b63\u5728\u8b80\u53d6\u7528\u6236\u7aef\u8a2d\u5b9a\u2026', 'Lecture de la configuration du client\u2026'),
 'Preparing configuration\u2026': ('\u6b63\u5728\u51c6\u5907\u914d\u7f6e\u2026', '\u6b63\u5728\u6e96\u5099\u8a2d\u5b9a\u2026', 'Pr\u00e9paration de la configuration\u2026'),
 'Preparing client setup\u2026': ('\u6b63\u5728\u51c6\u5907\u5ba2\u6237\u7aef\u63a5\u5165\u2026', '\u6b63\u5728\u6e96\u5099\u7528\u6236\u7aef\u8a2d\u5b9a\u2026', 'Pr\u00e9paration de l\u2019installation du client\u2026'),
 'Checking the bundled server and Blender bridge\u2026': ('\u6b63\u5728\u68c0\u67e5\u5185\u7f6e Server \u548c Blender \u6865\u63a5\u2026',
                                                     '\u6b63\u5728\u6aa2\u67e5\u5167\u5efa Server \u548c Blender \u6a4b\u63a5\u2026',
                                                     'V\u00e9rification du serveur int\u00e9gr\u00e9 et de la passerelle '
                                                     'Blender\u2026'),
 'Client setup is still running. Wait for it to finish before closing.': ('\u5ba2\u6237\u7aef\u914d\u7f6e\u4ecd\u5728\u8fdb\u884c\uff0c\u8bf7\u5b8c\u6210\u540e\u518d\u5173\u95ed\u3002',
                                                                          '\u7528\u6236\u7aef\u8a2d\u5b9a\u4ecd\u5728\u9032\u884c\uff0c\u8acb\u5b8c\u6210\u5f8c\u518d\u95dc\u9589\u3002',
                                                                          'L\u2019installation du client est en '
                                                                          'cours. Attendez la fin avant de '
                                                                          'fermer.'),
 'Wait for client setup to finish before closing.': ('\u8bf7\u7b49\u5f85\u5ba2\u6237\u7aef\u914d\u7f6e\u5b8c\u6210\u540e\u518d\u5173\u95ed\u3002',
                                                     '\u8acb\u7b49\u5f85\u7528\u6236\u7aef\u8a2d\u5b9a\u5b8c\u6210\u5f8c\u518d\u95dc\u9589\u3002',
                                                     'Attendez la fin de l\u2019installation du client avant de '
                                                     'fermer.'),
 'Could not start the MCP worker. {detail}': ('\u65e0\u6cd5\u542f\u52a8 MCP \u540e\u53f0\u7a0b\u5e8f\u3002{detail}',
                                              '\u7121\u6cd5\u555f\u52d5 MCP \u80cc\u666f\u7a0b\u5f0f\u3002{detail}',
                                              'Impossible de d\u00e9marrer le processus MCP. {detail}'),
 'MCP worker timed out. Try again.': ('MCP \u540e\u53f0\u64cd\u4f5c\u8d85\u65f6\uff0c\u8bf7\u91cd\u8bd5\u3002',
                                      'MCP \u80cc\u666f\u64cd\u4f5c\u903e\u6642\uff0c\u8acb\u91cd\u8a66\u3002',
                                      'Le processus MCP a expir\u00e9. R\u00e9essayez.'),
 'MCP worker stopped unexpectedly (exit {code}).': ('MCP \u540e\u53f0\u7a0b\u5e8f\u610f\u5916\u505c\u6b62\uff08\u9000\u51fa\u7801 {code}\uff09\u3002',
                                                    'MCP \u80cc\u666f\u7a0b\u5f0f\u610f\u5916\u505c\u6b62\uff08\u7d50\u675f\u4ee3\u78bc {code}\uff09\u3002',
                                                    'Le processus MCP s\u2019est arr\u00eat\u00e9 de mani\u00e8re inattendue '
                                                    '(code {code}).'),
 'MCP worker failed (exit {code}).': ('MCP \u540e\u53f0\u64cd\u4f5c\u5931\u8d25\uff08\u9000\u51fa\u7801 {code}\uff09\u3002',
                                      'MCP \u80cc\u666f\u64cd\u4f5c\u5931\u6557\uff08\u7d50\u675f\u4ee3\u78bc {code}\uff09\u3002',
                                      '\u00c9chec du processus MCP (code {code}).'),
 'Invalid MCP worker response (exit {code}). {detail}': ('MCP \u540e\u53f0\u54cd\u5e94\u65e0\u6548\uff08\u9000\u51fa\u7801 {code}\uff09\u3002{detail}',
                                                         'MCP \u80cc\u666f\u56de\u61c9\u7121\u6548\uff08\u7d50\u675f\u4ee3\u78bc {code}\uff09\u3002{detail}',
                                                         'R\u00e9ponse MCP non valide (code {code}). {detail}'),
 'Copied configuration for {client}.': ('\u5df2\u590d\u5236 {client} \u7684\u914d\u7f6e\u3002',
                                        '\u5df2\u8907\u88fd {client} \u7684\u8a2d\u5b9a\u3002',
                                        'Configuration copi\u00e9e pour {client}.'),
 'Configured {client}. Reload the client.': ('\u5df2\u914d\u7f6e {client}\uff0c\u8bf7\u91cd\u8f7d\u5ba2\u6237\u7aef\u3002',
                                             '\u5df2\u8a2d\u5b9a {client}\uff0c\u8acb\u91cd\u65b0\u8f09\u5165\u7528\u6236\u7aef\u3002',
                                             '{client} est configur\u00e9. Rechargez le client.'),
 'Could not open Cursor setup. Use Copy Config instead.': ('\u65e0\u6cd5\u6253\u5f00 Cursor \u5b89\u88c5\u786e\u8ba4\uff0c\u8bf7\u4f7f\u7528\u201c\u590d\u5236\u914d\u7f6e\u201d\u3002',
                                                           '\u7121\u6cd5\u958b\u555f Cursor \u5b89\u88dd\u78ba\u8a8d\uff0c\u8acb\u4f7f\u7528\u300c\u8907\u88fd\u8a2d\u5b9a\u300d\u3002',
                                                           'Impossible d\u2019ouvrir l\u2019installation de Cursor. '
                                                           'Utilisez Copier la configuration.'),
 'Opened Cursor setup. Confirm installation in Cursor.': ('\u5df2\u6253\u5f00 Cursor \u5b89\u88c5\u754c\u9762\uff0c\u8bf7\u5728 Cursor \u4e2d\u786e\u8ba4\u3002',
                                                          '\u5df2\u958b\u555f Cursor \u5b89\u88dd\u4ecb\u9762\uff0c\u8acb\u5728 Cursor \u4e2d\u78ba\u8a8d\u3002',
                                                          'Installation de Cursor ouverte. Confirmez dans '
                                                          'Cursor.'),
 'Update {client}?': ('\u66f4\u65b0 {client}\uff1f', '\u66f4\u65b0 {client}\uff1f', 'Mettre \u00e0 jour {client} ?'),
 'Update canceled. No configuration changed.': ('\u5df2\u53d6\u6d88\u66f4\u65b0\uff0c\u914d\u7f6e\u672a\u4fee\u6539\u3002',
                                                '\u5df2\u53d6\u6d88\u66f4\u65b0\uff0c\u8a2d\u5b9a\u672a\u4fee\u6539\u3002',
                                                'Mise \u00e0 jour annul\u00e9e. Aucune configuration modifi\u00e9e.'),
 'MCP operation failed: {detail}': ('MCP \u64cd\u4f5c\u5931\u8d25\uff1a{detail}',
                                    'MCP \u64cd\u4f5c\u5931\u6557\uff1a{detail}',
                                    '\u00c9chec de l\u2019op\u00e9ration MCP : {detail}'),
 'Configured; reload the client if needed': ('\u5df2\u914d\u7f6e\uff0c\u9700\u8981\u65f6\u8bf7\u91cd\u8f7d\u5ba2\u6237\u7aef',
                                             '\u5df2\u8a2d\u5b9a\uff0c\u9700\u8981\u6642\u8acb\u91cd\u65b0\u8f09\u5165\u7528\u6236\u7aef',
                                             'Configur\u00e9 ; rechargez le client si n\u00e9cessaire'),
 'Update the Blender path or bridge address': ('\u8bf7\u66f4\u65b0 Blender \u8def\u5f84\u6216\u6865\u63a5\u5730\u5740',
                                               '\u8acb\u66f4\u65b0 Blender \u8def\u5f91\u6216\u6a4b\u63a5\u4f4d\u5740',
                                               'Mettez \u00e0 jour le chemin de Blender ou l\u2019adresse de la '
                                               'passerelle'),
 'Already configured': ('\u5df2\u914d\u7f6e\uff0c\u65e0\u9700\u66f4\u6539', '\u5df2\u8a2d\u5b9a\uff0c\u7121\u9700\u8b8a\u66f4', 'D\u00e9j\u00e0 configur\u00e9'),
 'Configuration copied': ('\u914d\u7f6e\u5df2\u590d\u5236', '\u8a2d\u5b9a\u5df2\u8907\u88fd', 'Configuration copi\u00e9e'),
 'Configuration saved. Reload the AI client; complete its trust prompts.': ('\u914d\u7f6e\u5df2\u4fdd\u5b58\uff0c\u8bf7\u91cd\u8f7d AI \u5ba2\u6237\u7aef\u5e76\u786e\u8ba4\u4fe1\u4efb\u63d0\u793a\u3002',
                                                                            '\u8a2d\u5b9a\u5df2\u5132\u5b58\uff0c\u8acb\u91cd\u65b0\u8f09\u5165 AI \u7528\u6236\u7aef\u4e26\u78ba\u8a8d\u4fe1\u4efb\u63d0\u793a\u3002',
                                                                            'Configuration enregistr\u00e9e. '
                                                                            'Rechargez le client IA et '
                                                                            'validez ses demandes de '
                                                                            'confiance.'),
 'Complete the installation confirmation in Cursor, then refresh configuration status.': ('\u8bf7\u5728 Cursor '
                                                                                          '\u4e2d\u786e\u8ba4\u5b89\u88c5\uff0c\u518d\u5237\u65b0\u914d\u7f6e\u72b6\u6001\u3002',
                                                                                          '\u8acb\u5728 Cursor '
                                                                                          '\u4e2d\u78ba\u8a8d\u5b89\u88dd\uff0c\u518d\u91cd\u65b0\u6574\u7406\u8a2d\u5b9a\u72c0\u614b\u3002',
                                                                                          'Confirmez '
                                                                                          'l\u2019installation '
                                                                                          'dans Cursor, puis '
                                                                                          'actualisez l\u2019\u00e9tat '
                                                                                          'de '
                                                                                          'configuration.'),
 'Bundled MCP Server and this Blender bridge passed the check. AI client sessions were not checked.': ('\u5185\u7f6e '
                                                                                                       'MCP '
                                                                                                       'Server '
                                                                                                       '\u4e0e\u5f53\u524d '
                                                                                                       'Blender '
                                                                                                       '\u6865\u63a5\u68c0\u67e5\u901a\u8fc7\uff0c\u672a\u68c0\u67e5 '
                                                                                                       'AI '
                                                                                                       '\u5ba2\u6237\u7aef\u4f1a\u8bdd\u3002',
                                                                                                       '\u5167\u5efa '
                                                                                                       'MCP '
                                                                                                       'Server '
                                                                                                       '\u8207\u76ee\u524d '
                                                                                                       'Blender '
                                                                                                       '\u6a4b\u63a5\u6aa2\u67e5\u901a\u904e\uff0c\u672a\u6aa2\u67e5 '
                                                                                                       'AI '
                                                                                                       '\u7528\u6236\u7aef\u5de5\u4f5c\u968e\u6bb5\u3002',
                                                                                                       'Le '
                                                                                                       'serveur '
                                                                                                       'MCP '
                                                                                                       'int\u00e9gr\u00e9 '
                                                                                                       'et '
                                                                                                       'cette '
                                                                                                       'passerelle '
                                                                                                       'Blender '
                                                                                                       'ont '
                                                                                                       'pass\u00e9 '
                                                                                                       'le '
                                                                                                       'contr\u00f4le. '
                                                                                                       'Les '
                                                                                                       'sessions '
                                                                                                       'des '
                                                                                                       'clients '
                                                                                                       'IA '
                                                                                                       'n\u2019ont '
                                                                                                       'pas '
                                                                                                       '\u00e9t\u00e9 '
                                                                                                       'v\u00e9rifi\u00e9es.'),
 'The bundled Python or Blender executable is missing': ('\u7f3a\u5c11\u5185\u7f6e Python \u6216 Blender \u7a0b\u5e8f',
                                                         '\u7f3a\u5c11\u5167\u5efa Python \u6216 Blender \u7a0b\u5f0f',
                                                         'Le Python int\u00e9gr\u00e9 ou l\u2019ex\u00e9cutable Blender est '
                                                         'absent'),
 'Choose the real configuration file instead of a symbolic link': ('\u8bf7\u4f7f\u7528\u5b9e\u9645\u914d\u7f6e\u6587\u4ef6\uff0c\u800c\u975e\u7b26\u53f7\u94fe\u63a5',
                                                                   '\u8acb\u4f7f\u7528\u5be6\u969b\u8a2d\u5b9a\u6a94\uff0c\u800c\u975e\u7b26\u865f\u9023\u7d50',
                                                                   'Choisissez le fichier de configuration '
                                                                   'r\u00e9el plut\u00f4t qu\u2019un lien symbolique'),
 'Configuration root must be an object/table': ('\u914d\u7f6e\u6839\u8282\u70b9\u5fc5\u987b\u662f\u5bf9\u8c61\u6216\u8868',
                                                '\u8a2d\u5b9a\u6839\u7bc0\u9ede\u5fc5\u9808\u662f\u7269\u4ef6\u6216\u8868\u683c',
                                                'La racine de configuration doit \u00eatre un objet ou une table'),
 'Existing ICP server entry must be an object/table': ('\u5df2\u6709 ICP \u670d\u52a1\u6761\u76ee\u5fc5\u987b\u662f\u5bf9\u8c61\u6216\u8868',
                                                       '\u65e2\u6709 ICP \u670d\u52d9\u9805\u76ee\u5fc5\u9808\u662f\u7269\u4ef6\u6216\u8868\u683c',
                                                       'L\u2019entr\u00e9e ICP existante doit \u00eatre un objet ou une '
                                                       'table'),
 'Configuration is read-only': ('\u914d\u7f6e\u6587\u4ef6\u4e3a\u53ea\u8bfb', '\u8a2d\u5b9a\u6a94\u70ba\u552f\u8b80', 'La configuration est en lecture seule'),
 'Configuration changed while preparing the update; retry': ('\u51c6\u5907\u66f4\u65b0\u65f6\u914d\u7f6e\u53d1\u751f\u4e86\u53d8\u5316\uff0c\u8bf7\u91cd\u8bd5',
                                                             '\u6e96\u5099\u66f4\u65b0\u6642\u8a2d\u5b9a\u767c\u751f\u8b8a\u66f4\uff0c\u8acb\u91cd\u8a66',
                                                             'La configuration a chang\u00e9 pendant la '
                                                             'pr\u00e9paration ; r\u00e9essayez'),
 'Configuration readback did not match; the backup is retained': ('\u914d\u7f6e\u56de\u8bfb\u4e0d\u4e00\u81f4\uff0c\u5df2\u4fdd\u7559\u5907\u4efd',
                                                                  '\u8a2d\u5b9a\u8b80\u56de\u4e0d\u4e00\u81f4\uff0c\u5df2\u4fdd\u7559\u5099\u4efd',
                                                                  'La relecture ne correspond pas ; la '
                                                                  'sauvegarde est conserv\u00e9e'),
 'Existing env must be an object/table': ('\u5df2\u6709 env \u5fc5\u987b\u662f\u5bf9\u8c61\u6216\u8868',
                                          '\u65e2\u6709 env \u5fc5\u9808\u662f\u7269\u4ef6\u6216\u8868\u683c',
                                          'Le champ env existant doit \u00eatre un objet ou une table'),
 'Existing ICP entry uses a different transport; copy the configuration to review it': ('\u5df2\u6709 ICP '
                                                                                        '\u6761\u76ee\u4f7f\u7528\u5176\u4ed6\u4f20\u8f93\u65b9\u5f0f\uff0c\u8bf7\u590d\u5236\u914d\u7f6e\u540e\u68c0\u67e5',
                                                                                        '\u65e2\u6709 ICP '
                                                                                        '\u9805\u76ee\u4f7f\u7528\u5176\u4ed6\u50b3\u8f38\u65b9\u5f0f\uff0c\u8acb\u8907\u88fd\u8a2d\u5b9a\u5f8c\u6aa2\u67e5',
                                                                                        'L\u2019entr\u00e9e ICP '
                                                                                        'utilise un autre '
                                                                                        'transport ; copiez '
                                                                                        'la configuration '
                                                                                        'pour l\u2019examiner'),
 'ICP entry failed readback': ('ICP \u6761\u76ee\u56de\u8bfb\u5931\u8d25', 'ICP \u9805\u76ee\u8b80\u56de\u5931\u6557', '\u00c9chec de la relecture de l\u2019entr\u00e9e ICP'),
 'Expected 28 ICP tools': ('\u9884\u671f\u5e94\u63d0\u4f9b 28 \u4e2a ICP \u5de5\u5177', '\u9810\u671f\u61c9\u63d0\u4f9b 28 \u500b ICP \u5de5\u5177', '28 outils ICP sont attendus'),
 'The bridge did not complete the read-only identity check': ('\u6865\u63a5\u672a\u5b8c\u6210\u53ea\u8bfb\u8eab\u4efd\u68c0\u67e5',
                                                              '\u6a4b\u63a5\u672a\u5b8c\u6210\u552f\u8b80\u8eab\u5206\u6aa2\u67e5',
                                                              'La passerelle n\u2019a pas termin\u00e9 la v\u00e9rification '
                                                              'd\u2019identit\u00e9 en lecture seule'),
 'The bridge does not belong to this Blender process': ('\u6865\u63a5\u4e0d\u5c5e\u4e8e\u5f53\u524d Blender \u8fdb\u7a0b',
                                                        '\u6a4b\u63a5\u4e0d\u5c6c\u65bc\u76ee\u524d Blender \u8655\u7406\u7a0b\u5e8f',
                                                        'La passerelle n\u2019appartient pas \u00e0 ce processus '
                                                        'Blender'),
 'The bridge is connected to another Blender installation': ('\u6865\u63a5\u8fde\u63a5\u5230\u4e86\u5176\u4ed6 Blender \u5b89\u88c5',
                                                             '\u6a4b\u63a5\u9023\u63a5\u5230\u5176\u4ed6 Blender \u5b89\u88dd',
                                                             'La passerelle est connect\u00e9e \u00e0 une autre '
                                                             'installation de Blender'),
 'A host and port 1024..65535 are required': ('\u8bf7\u6307\u5b9a\u4e3b\u673a\u53ca 1024 \u81f3 65535 \u7684\u7aef\u53e3',
                                              '\u8acb\u6307\u5b9a\u4e3b\u6a5f\u53ca 1024 \u81f3 65535 \u7684\u9023\u63a5\u57e0',
                                              'Indiquez un h\u00f4te et un port entre 1024 et 65535'),
 'Select a client': ('\u8bf7\u9009\u62e9\u5ba2\u6237\u7aef', '\u8acb\u9078\u64c7\u7528\u6236\u7aef', 'S\u00e9lectionnez un client'),
 'Cannot read configuration: {detail}': ('\u65e0\u6cd5\u8bfb\u53d6\u914d\u7f6e\uff1a{detail}',
                                         '\u7121\u6cd5\u8b80\u53d6\u8a2d\u5b9a\uff1a{detail}',
                                         'Impossible de lire la configuration : {detail}'),
 'Duplicate configuration key: {detail}': ('\u914d\u7f6e\u952e\u91cd\u590d\uff1a{detail}',
                                           '\u8a2d\u5b9a\u9375\u91cd\u8907\uff1a{detail}',
                                           'Cl\u00e9 de configuration en double : {detail}'),
 '{key} must be an object/table': ('{key} \u5fc5\u987b\u662f\u5bf9\u8c61\u6216\u8868',
                                   '{key} \u5fc5\u9808\u662f\u7269\u4ef6\u6216\u8868\u683c',
                                   '{key} doit \u00eatre un objet ou une table'),
 'Unexpected server identity: {detail}': ('\u670d\u52a1\u8eab\u4efd\u4e0d\u7b26\uff1a{detail}',
                                          '\u670d\u52d9\u8eab\u5206\u4e0d\u7b26\uff1a{detail}',
                                          'Identit\u00e9 du serveur inattendue : {detail}'),
 'Update this ICP entry?\nCurrent: {current}\nNew: {new}\nOther MCP entries and tool policies are kept.': ('\u66f4\u65b0\u6b64 '
                                                                                                           'ICP '
                                                                                                           '\u6761\u76ee\uff1f\n'
                                                                                                           '\u5f53\u524d\uff1a{current}\n'
                                                                                                           '\u65b0\u503c\uff1a{new}\n'
                                                                                                           '\u5176\u4ed6 '
                                                                                                           'MCP '
                                                                                                           '\u6761\u76ee\u548c\u5de5\u5177\u7b56\u7565\u5c06\u4fdd\u7559\u3002',
                                                                                                           '\u66f4\u65b0\u6b64 '
                                                                                                           'ICP '
                                                                                                           '\u9805\u76ee\uff1f\n'
                                                                                                           '\u76ee\u524d\uff1a{current}\n'
                                                                                                           '\u65b0\u503c\uff1a{new}\n'
                                                                                                           '\u5176\u4ed6 '
                                                                                                           'MCP '
                                                                                                           '\u9805\u76ee\u548c\u5de5\u5177\u539f\u5247\u5c07\u4fdd\u7559\u3002',
                                                                                                           'Mettre '
                                                                                                           '\u00e0 '
                                                                                                           'jour '
                                                                                                           'cette '
                                                                                                           'entr\u00e9e '
                                                                                                           'ICP '
                                                                                                           '?\n'
                                                                                                           'Actuel '
                                                                                                           ': '
                                                                                                           '{current}\n'
                                                                                                           'Nouveau '
                                                                                                           ': '
                                                                                                           '{new}\n'
                                                                                                           'Les '
                                                                                                           'autres '
                                                                                                           'entr\u00e9es '
                                                                                                           'MCP '
                                                                                                           'et '
                                                                                                           'les '
                                                                                                           'r\u00e8gles '
                                                                                                           'des '
                                                                                                           'outils '
                                                                                                           'sont '
                                                                                                           'conserv\u00e9es.'),
 'Automatically start the MCP bridge server when Blender starts.\nWithout this, you must manually start from the preferences UI.\n(ignored in background mode)': ('\u968f '
                                                                                                                                                                  'Blender '
                                                                                                                                                                  '\u542f\u52a8\u81ea\u52a8\u542f\u52a8 '
                                                                                                                                                                  'MCP '
                                                                                                                                                                  '\u6865\u63a5\u3002\n'
                                                                                                                                                                  '\u5173\u95ed\u540e\u9700\u8981\u5728\u504f\u597d\u8bbe\u7f6e\u4e2d\u624b\u52a8\u542f\u52a8\u3002\n'
                                                                                                                                                                  '\uff08\u540e\u53f0\u6a21\u5f0f\u5ffd\u7565\u6b64\u9879\uff09',
                                                                                                                                                                  '\u96a8 '
                                                                                                                                                                  'Blender '
                                                                                                                                                                  '\u555f\u52d5\u81ea\u52d5\u555f\u52d5 '
                                                                                                                                                                  'MCP '
                                                                                                                                                                  '\u6a4b\u63a5\u3002\n'
                                                                                                                                                                  '\u95dc\u9589\u5f8c\u9700\u8981\u5728\u504f\u597d\u8a2d\u5b9a\u4e2d\u624b\u52d5\u555f\u52d5\u3002\n'
                                                                                                                                                                  '\uff08\u80cc\u666f\u6a21\u5f0f\u5ffd\u7565\u6b64\u9805\uff09',
                                                                                                                                                                  'D\u00e9marrer '
                                                                                                                                                                  'automatiquement '
                                                                                                                                                                  'la '
                                                                                                                                                                  'passerelle '
                                                                                                                                                                  'MCP '
                                                                                                                                                                  'avec '
                                                                                                                                                                  'Blender.\n'
                                                                                                                                                                  'Sinon, '
                                                                                                                                                                  'd\u00e9marrez-la '
                                                                                                                                                                  'manuellement '
                                                                                                                                                                  'dans '
                                                                                                                                                                  'les '
                                                                                                                                                                  'pr\u00e9f\u00e9rences.\n'
                                                                                                                                                                  '(Ignor\u00e9 '
                                                                                                                                                                  'en '
                                                                                                                                                                  'arri\u00e8re-plan)'),
 "Seconds to wait after Blender starts before auto-starting the server.\nAvoids adding overhead to Blender's startup sequence": ('Blender '
                                                                                                                                 '\u542f\u52a8\u540e\u7b49\u5f85\u591a\u5c11\u79d2\u518d\u81ea\u52a8\u542f\u52a8\u670d\u52a1\u3002\n'
                                                                                                                                 '\u907f\u514d\u62d6\u6162 '
                                                                                                                                 'Blender '
                                                                                                                                 '\u542f\u52a8\u3002',
                                                                                                                                 'Blender '
                                                                                                                                 '\u555f\u52d5\u5f8c\u7b49\u5f85\u591a\u5c11\u79d2\u518d\u81ea\u52d5\u555f\u52d5\u670d\u52d9\u3002\n'
                                                                                                                                 '\u907f\u514d\u62d6\u6162 '
                                                                                                                                 'Blender '
                                                                                                                                 '\u555f\u52d5\u3002',
                                                                                                                                 'D\u00e9lai '
                                                                                                                                 'en '
                                                                                                                                 'secondes '
                                                                                                                                 'apr\u00e8s '
                                                                                                                                 'le '
                                                                                                                                 'd\u00e9marrage '
                                                                                                                                 'de '
                                                                                                                                 'Blender '
                                                                                                                                 'avant '
                                                                                                                                 'le '
                                                                                                                                 'lancement '
                                                                                                                                 'automatique.\n'
                                                                                                                                 '\u00c9vite '
                                                                                                                                 'de '
                                                                                                                                 'ralentir '
                                                                                                                                 'le '
                                                                                                                                 'd\u00e9marrage '
                                                                                                                                 'de '
                                                                                                                                 'Blender.'),
 'Print every tool request and response status to the terminal': ('\u5728\u7ec8\u7aef\u8f93\u51fa\u6bcf\u6b21\u5de5\u5177\u8bf7\u6c42\u548c\u54cd\u5e94\u72b6\u6001',
                                                                  '\u5728\u7d42\u7aef\u6a5f\u8f38\u51fa\u6bcf\u6b21\u5de5\u5177\u8acb\u6c42\u548c\u56de\u61c9\u72c0\u614b',
                                                                  'Afficher chaque requ\u00eate d\u2019outil et son '
                                                                  '\u00e9tat de r\u00e9ponse dans le terminal'),
 'Seconds between queue polling ticks in interactive mode': ('\u4ea4\u4e92\u6a21\u5f0f\u4e0b\u961f\u5217\u8f6e\u8be2\u4e4b\u95f4\u7684\u79d2\u6570',
                                                             '\u4e92\u52d5\u6a21\u5f0f\u4e0b\u4f47\u5217\u8f2a\u8a62\u4e4b\u9593\u7684\u79d2\u6578',
                                                             'Secondes entre deux scrutations de la file en '
                                                             'mode interactif'),
 'Seconds between queue polling ticks while idle (no pending work)': ('\u7a7a\u95f2\u65f6\uff08\u65e0\u5f85\u5904\u7406\u4efb\u52a1\uff09\u961f\u5217\u8f6e\u8be2\u4e4b\u95f4\u7684\u79d2\u6570',
                                                                      '\u9592\u7f6e\u6642\uff08\u7121\u5f85\u8655\u7406\u5de5\u4f5c\uff09\u4f47\u5217\u8f2a\u8a62\u4e4b\u9593\u7684\u79d2\u6578',
                                                                      'Secondes entre les scrutations au '
                                                                      'repos (aucune t\u00e2che en attente)'),
 'Seconds of inactivity before switching to the idle polling interval': ('\u65e0\u6d3b\u52a8\u591a\u5c11\u79d2\u540e\u5207\u6362\u5230\u7a7a\u95f2\u8f6e\u8be2\u95f4\u9694',
                                                                         '\u7121\u6d3b\u52d5\u591a\u5c11\u79d2\u5f8c\u5207\u63db\u81f3\u9592\u7f6e\u8f2a\u8a62\u9593\u9694',
                                                                         'Secondes d\u2019inactivit\u00e9 avant le '
                                                                         'passage \u00e0 l\u2019intervalle de repos'),
 'Configuration changed since confirmation; retry': ('\u914d\u7f6e\u5728\u786e\u8ba4\u540e\u53d1\u751f\u4e86\u53d8\u5316\uff0c\u8bf7\u91cd\u8bd5',
                                                     '\u8a2d\u5b9a\u5728\u78ba\u8a8d\u5f8c\u767c\u751f\u8b8a\u66f4\uff0c\u8acb\u91cd\u8a66',
                                                     'La configuration a chang\u00e9 depuis la confirmation ; '
                                                     'r\u00e9essayez'),
 'Configuration is being updated; retry': ('\u914d\u7f6e\u6b63\u5728\u66f4\u65b0\uff0c\u8bf7\u91cd\u8bd5',
                                           '\u8a2d\u5b9a\u6b63\u5728\u66f4\u65b0\uff0c\u8acb\u91cd\u8a66',
                                           'La configuration est en cours de modification ; r\u00e9essayez'),
 'Client setup stopped. Check configuration status; a completed update may remain.': ('\u5ba2\u6237\u7aef\u914d\u7f6e\u64cd\u4f5c\u5df2\u505c\u6b62\uff0c\u8bf7\u68c0\u67e5\u914d\u7f6e\u72b6\u6001\uff1b\u5df2\u5b8c\u6210\u7684\u66f4\u65b0\u53ef\u80fd\u4ecd\u7136\u4fdd\u7559\u3002',
                                                                                      '\u7528\u6236\u7aef\u8a2d\u5b9a\u4f5c\u696d\u5df2\u505c\u6b62\uff0c\u8acb\u6aa2\u67e5\u8a2d\u5b9a\u72c0\u614b\uff1b\u5df2\u5b8c\u6210\u7684\u66f4\u65b0\u53ef\u80fd\u4ecd\u6703\u4fdd\u7559\u3002',
                                                                                      'La configuration du '
                                                                                      'client est arr\u00eat\u00e9e. '
                                                                                      'V\u00e9rifiez son \u00e9tat ; '
                                                                                      'une mise \u00e0 jour '
                                                                                      'termin\u00e9e peut \u00eatre '
                                                                                      'conserv\u00e9e.')}

_TRANSLATIONS = {
    locale: {(context, source): values[index]
             for source, values in _MESSAGES.items()
             for context in (CONTEXT,)}
    for index, locale in enumerate(('zh_HANS', 'zh_HANT', 'fr_FR'))
}

def get_translation_dictionary():
    return {locale: dict(messages) for locale, messages in _TRANSLATIONS.items()}

def register_translations():
    global _REGISTERED
    if not _REGISTERED:
        bpy.app.translations.register(_DOMAIN, _TRANSLATIONS)
        _REGISTERED = True

def unregister_translations():
    global _REGISTERED
    if _REGISTERED:
        bpy.app.translations.unregister(_DOMAIN)
        _REGISTERED = False

def pgettext_iface(text):
    return bpy.app.translations.pgettext_iface(text, CONTEXT)

def pgettext_tip(text):
    return bpy.app.translations.pgettext_tip(text, CONTEXT)

def pgettext_rpt(text):
    return bpy.app.translations.pgettext_rpt(text, CONTEXT)

# Only catalog-declared templates are matched. Paths and original OS diagnostics
# remain values, never keys or text to rewrite. No scene/config/protocol mutation.
_TEMPLATES = []
for _source in _MESSAGES:
    _parts = list(string.Formatter().parse(_source))
    if any(field is not None and field for _, field, _, _ in _parts):
        _expression = ''.join(re.escape(literal) + ('(?P<' + field + '>.*?)' if field else '')
                              for literal, field, _, _ in _parts)
        _TEMPLATES.append((_source, re.compile(_expression, re.DOTALL)))

def translate_message(text, lookup=pgettext_rpt, _depth=0):
    if not text:
        return text
    translated = lookup(text)
    if translated != text or text in _MESSAGES:
        return translated
    for source, expression in _TEMPLATES:
        match = expression.fullmatch(text)
        if match:
            values = match.groupdict()
            if 'detail' in values and _depth < 1:
                # Translate a known nested application error, preserving system detail.
                detail = values['detail']
                values['detail'] = translate_message(detail, lookup, _depth + 1)
            return lookup(source).format(**values)
    if _depth:
        return text
    return lookup('MCP operation failed: {detail}').format(detail=text)
