// SPDX-License-Identifier: MPL-2.0
// Saves the open Unity scene as one .glb for blood-engine. Needs the package com.unity.cloud.gltfast.
// Put this folder in Assets/ and choose Tools > Export scene for blood-engine, or without a window:
//   Unity -batchmode -projectPath PROJECT -executeMethod ExportForBlood.Batch -scene Assets/Main.unity -glb out.glb
// Without -quit: the script closes Unity itself when the file is written.
using System;
using System.Linq;
using System.Threading.Tasks;
using GLTFast;
using GLTFast.Export;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

public static class ExportForBlood
{
    [MenuItem("Tools/Export scene for blood-engine")]
    static async void Menu()
    {
        var path = EditorUtility.SaveFilePanel("Export for blood-engine", "", SceneManager.GetActiveScene().name, "glb");
        if (path.Length > 0) Debug.Log(await Write(path) ? "Wrote " + path : "The export failed; see the messages above.");
    }

    public static async void Batch()
    {
        var ok = false;
        try
        {
            EditorSceneManager.OpenScene(Argument("-scene"));
            ok = await Write(Argument("-glb"));
        }
        catch (Exception e) { Debug.LogException(e); }
        EditorApplication.Exit(ok ? 0 : 1);
    }

    static string Argument(string name)
    {
        var all = Environment.GetCommandLineArgs();
        var at = Array.IndexOf(all, name);
        if (at < 0 || at + 1 >= all.Length) throw new ArgumentException("missing " + name);
        return all[at + 1];
    }

    static async Task<bool> Write(string path)
    {
        var settings = new ExportSettings { Format = GltfFormat.Binary, FileConflictResolution = FileConflictResolution.Overwrite };
        var export = new GameObjectExport(settings, new GameObjectExportSettings { OnlyActiveInHierarchy = true, DisabledComponents = false });
        var scene = SceneManager.GetActiveScene();
        return export.AddScene(scene.GetRootGameObjects().Where(o => o.activeInHierarchy).ToArray(), scene.name)
            && await export.SaveToFileAndDispose(path);
    }
}
